// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "redw/secure_cookies.h"

#include "services/netscape_cookies.h"
#include "web/cookie_exporter.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QDateTime>
#include <QFile>
#include <QIODevice>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStringList>
#include <QTimeZone>
#include <QWebEngineCookieStore>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#include <dpapi.h>
#endif

using namespace Qt::StringLiterals;

namespace redw {

namespace {

Q_LOGGING_CATEGORY(lcCookies, "redw.cookies")

constexpr quint32 kMagic = 0x52574B31; // "RWK1"
constexpr quint32 kVersion = 1;
constexpr int kSaveDelayMs = 1500;

#ifdef Q_OS_WIN
// Ties the file to RedW: another program's DPAPI blob does not open as ours.
const QByteArray& entropy()
{
    static const QByteArray value = QByteArrayLiteral("RedW browser cookie store v1");
    return value;
}
#endif

} // namespace

namespace cookies {

QByteArray serialize(const QList<QNetworkCookie>& list)
{
    QByteArray out;
    QDataStream s(&out, QIODevice::WriteOnly);
    s.setVersion(QDataStream::Qt_6_0);
    s << kMagic << kVersion << static_cast<quint32>(list.size());
    for (const QNetworkCookie& c : list) {
        const qint64 expiry = c.isSessionCookie() ? -1 : c.expirationDate().toMSecsSinceEpoch();
        s << c.name() << c.value() << c.domain() << c.path() << expiry << c.isSecure() << c.isHttpOnly()
          << static_cast<qint32>(c.sameSitePolicy());
    }
    return out;
}

std::optional<QList<QNetworkCookie>> deserialize(const QByteArray& data)
{
    QDataStream s(data);
    s.setVersion(QDataStream::Qt_6_0);
    quint32 magic = 0;
    quint32 version = 0;
    quint32 count = 0;
    s >> magic >> version >> count;
    if (s.status() != QDataStream::Ok || magic != kMagic || version != kVersion || count > 100000) {
        return std::nullopt;
    }
    QList<QNetworkCookie> list;
    list.reserve(static_cast<qsizetype>(count));
    for (quint32 i = 0; i < count; ++i) {
        QByteArray name;
        QByteArray value;
        QString domain;
        QString path;
        qint64 expiry = -1;
        bool secure = false;
        bool httpOnly = false;
        qint32 sameSite = 0;
        s >> name >> value >> domain >> path >> expiry >> secure >> httpOnly >> sameSite;
        if (s.status() != QDataStream::Ok) {
            return std::nullopt;
        }
        QNetworkCookie c(name, value);
        c.setDomain(domain);
        c.setPath(path);
        if (expiry >= 0) {
            c.setExpirationDate(QDateTime::fromMSecsSinceEpoch(expiry, QTimeZone::UTC));
        }
        c.setSecure(secure);
        c.setHttpOnly(httpOnly);
        c.setSameSitePolicy(static_cast<QNetworkCookie::SameSite>(sameSite));
        list.append(c);
    }
    return list;
}

QByteArray protect(const QByteArray& plain)
{
#ifdef Q_OS_WIN
    DATA_BLOB in{static_cast<DWORD>(plain.size()), reinterpret_cast<BYTE*>(const_cast<char*>(plain.data()))};
    DATA_BLOB extra{static_cast<DWORD>(entropy().size()),
                    reinterpret_cast<BYTE*>(const_cast<char*>(entropy().data()))};
    DATA_BLOB out{};
    if (!CryptProtectData(&in, L"RedW cookies", &extra, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        qCWarning(lcCookies) << "CryptProtectData failed:" << GetLastError();
        return {};
    }
    QByteArray sealed(reinterpret_cast<const char*>(out.pbData), static_cast<qsizetype>(out.cbData));
    LocalFree(out.pbData);
    return sealed;
#else
    Q_UNUSED(plain);
    return {};
#endif
}

std::optional<QByteArray> unprotect(const QByteArray& sealed)
{
#ifdef Q_OS_WIN
    DATA_BLOB in{static_cast<DWORD>(sealed.size()), reinterpret_cast<BYTE*>(const_cast<char*>(sealed.data()))};
    DATA_BLOB extra{static_cast<DWORD>(entropy().size()),
                    reinterpret_cast<BYTE*>(const_cast<char*>(entropy().data()))};
    DATA_BLOB out{};
    if (!CryptUnprotectData(&in, nullptr, &extra, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return std::nullopt;
    }
    QByteArray plain(reinterpret_cast<const char*>(out.pbData), static_cast<qsizetype>(out.cbData));
    SecureZeroMemory(out.pbData, out.cbData);
    LocalFree(out.pbData);
    return plain;
#else
    Q_UNUSED(sealed);
    return std::nullopt;
#endif
}

QNetworkCookie forStore(const QNetworkCookie& cookie)
{
    QNetworkCookie c = cookie;
    if (!c.domain().startsWith(u'.')) {
        c.setDomain(QString()); // host-only: the origin says which host
    }
    return c;
}

QUrl originFor(const QNetworkCookie& cookie)
{
    QString host = cookie.domain();
    if (host.startsWith(u'.')) {
        host.remove(0, 1);
    }
    QUrl url;
    url.setScheme(u"https"_s);
    url.setHost(host);
    url.setPath(u"/"_s);
    return url;
}

bool isExpired(const QNetworkCookie& cookie)
{
    return !cookie.isSessionCookie() && cookie.expirationDate() < QDateTime::currentDateTimeUtc();
}

} // namespace cookies

QWebEngineProfile::PersistentCookiesPolicy cookiesPolicy(QWebEngineProfile::PersistentCookiesPolicy upstream)
{
#ifdef Q_OS_WIN
    Q_UNUSED(upstream);
    return QWebEngineProfile::NoPersistentCookies;
#else
    return upstream;
#endif
}

void installSecureCookies(QWebEngineProfile& profile, red::web::CookieExporter& exporter)
{
#ifdef Q_OS_WIN
    const QString dir = profile.persistentStoragePath();
    auto* store = new SecureCookieStore(profile.cookieStore(), dir + u"/Cookies.redw"_s, dir + u"/Cookies"_s,
                                        &profile);
    exporter.seed(store->restore());
#else
    Q_UNUSED(profile);
    Q_UNUSED(exporter);
#endif
}

SecureCookieStore::SecureCookieStore(QWebEngineCookieStore* store, QString filePath, QString legacyDatabase,
                                     QObject* parent)
    : QObject(parent)
    , m_store(store)
    , m_filePath(std::move(filePath))
    , m_legacyDatabase(std::move(legacyDatabase))
{
    m_saveTimer.setSingleShot(true);
    m_saveTimer.setInterval(kSaveDelayMs);
    connect(&m_saveTimer, &QTimer::timeout, this, &SecureCookieStore::flush);
    connect(store, &QWebEngineCookieStore::cookieAdded, this, &SecureCookieStore::handleAdded);
    connect(store, &QWebEngineCookieStore::cookieRemoved, this, &SecureCookieStore::handleRemoved);
    if (QCoreApplication::instance()) {
        connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &SecureCookieStore::flush);
    }
}

SecureCookieStore::~SecureCookieStore()
{
    flush();
}

QString SecureCookieStore::keyOf(const QNetworkCookie& cookie)
{
    return cookie.domain() + u'|' + cookie.path() + u'|' + QString::fromUtf8(cookie.name());
}

QList<QNetworkCookie> SecureCookieStore::restore()
{
    QList<QNetworkCookie> loaded;
    bool migrated = false;
    QFile file(m_filePath);
    if (file.exists()) {
        if (file.open(QIODevice::ReadOnly)) {
            const auto plain = cookies::unprotect(file.readAll());
            const auto list = plain ? cookies::deserialize(*plain) : std::nullopt;
            if (list) {
                loaded = *list;
            } else {
                // Another Windows user or PC (a portable copy moved), or damage: start signed out.
                qCWarning(lcCookies) << "cookie store cannot be opened by this Windows user; starting signed out";
            }
        }
    } else if (QFile::exists(m_legacyDatabase)) {
        loaded = red::services::readChromiumCookieDatabase(m_legacyDatabase);
        migrated = true;
    }

    QList<QNetworkCookie> restored;
    for (const QNetworkCookie& c : std::as_const(loaded)) {
        if (cookies::isExpired(c)) {
            continue;
        }
        m_cookies.insert(keyOf(c), c);
        m_store->setCookie(cookies::forStore(c), cookies::originFor(c));
        restored.append(c);
    }
    qCInfo(lcCookies) << "restored" << restored.size() << "cookies" << (migrated ? "(imported plain store)" : "");

    if (migrated) {
        m_dirty = true;
        flush();
        if (QFile::exists(m_filePath)) {
            for (const QString& suffix : {u""_s, u"-journal"_s, u"-wal"_s, u"-shm"_s}) {
                QFile::remove(m_legacyDatabase + suffix);
            }
            qCInfo(lcCookies) << "plain cookie database removed";
        }
    }
    return restored;
}

void SecureCookieStore::handleAdded(const QNetworkCookie& cookie)
{
    // Chromium reports host-only cookies with their host as the domain; keep that form
    // (forStore() turns it back into a host-only cookie on restore).
    m_cookies.insert(keyOf(cookie), cookie);
    scheduleSave();
}

void SecureCookieStore::handleRemoved(const QNetworkCookie& cookie)
{
    if (m_cookies.remove(keyOf(cookie))) {
        scheduleSave();
    }
}

void SecureCookieStore::scheduleSave()
{
    m_dirty = true;
    if (!m_saveTimer.isActive()) {
        m_saveTimer.start();
    }
}

void SecureCookieStore::flush()
{
    m_saveTimer.stop();
    if (!m_dirty) {
        return;
    }
    QList<QNetworkCookie> live;
    live.reserve(m_cookies.size());
    for (const QNetworkCookie& c : std::as_const(m_cookies)) {
        if (!cookies::isExpired(c)) {
            live.append(c);
        }
    }
    QByteArray plain = cookies::serialize(live);
    const QByteArray sealed = cookies::protect(plain);
    plain.fill('\0');
    if (sealed.isEmpty()) {
        return; // keep m_dirty: the next change retries
    }
    QSaveFile out(m_filePath);
    if (!out.open(QIODevice::WriteOnly) || out.write(sealed) != sealed.size() || !out.commit()) {
        qCWarning(lcCookies) << "cannot write" << m_filePath << out.errorString();
        return;
    }
    m_dirty = false;
    qCDebug(lcCookies) << "saved" << live.size() << "cookies";
    if (lcCookies().isDebugEnabled()) {
        QStringList keys; // names and domains only, never values
        for (const QNetworkCookie& c : std::as_const(live)) {
            keys << keyOf(c);
        }
        keys.sort();
        qCDebug(lcCookies) << "keys:" << keys.join(u", "_s);
    }
}

} // namespace redw
