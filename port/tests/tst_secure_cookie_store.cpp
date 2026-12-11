// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
// SecureCookieStore against a real Qt WebEngine cookie store: a cookie set in one profile
// is written encrypted and comes back in a fresh profile, including host-only __Host-
// cookies, which Chromium rejects when they carry a Domain attribute.
#include "redw/secure_cookies.h"

#include <QApplication>
#include <QDateTime>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QWebEngineCookieStore>
#include <QWebEnginePage>
#include <QWebEngineProfile>

using namespace Qt::StringLiterals;

namespace {

QNetworkCookie cookie(const QByteArray& name, const QString& domain)
{
    QNetworkCookie c(name, "v-" + name);
    c.setDomain(domain);
    c.setPath(u"/"_s);
    c.setSecure(true);
    c.setHttpOnly(true);
    c.setExpirationDate(QDateTime::currentDateTimeUtc().addDays(30));
    return c;
}

bool has(const QList<QNetworkCookie>& list, const QByteArray& name, const QString& domain)
{
    for (const QNetworkCookie& c : list) {
        if (c.name() == name && c.domain() == domain) {
            return true;
        }
    }
    return false;
}

} // namespace

class TestSecureCookieStore : public QObject
{
    Q_OBJECT

    // The cookie store starts with the profile's network context, on the first load.
    static void startNetwork(QWebEnginePage& page)
    {
        QSignalSpy loaded(&page, &QWebEnginePage::loadFinished);
        page.setHtml(u"<p>x</p>"_s);
        QVERIFY(loaded.wait(20000));
    }

private Q_SLOTS:
    void survivesARestart()
    {
#ifndef Q_OS_WIN
        QSKIP("the encrypted store is Windows-only");
#else
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString file = dir.filePath(u"Cookies.redw"_s);
        const QString legacy = dir.filePath(u"Cookies"_s); // absent

        {
            QWebEngineProfile profile; // off the record: nothing of Chromium's own on disk
            QWebEnginePage page(&profile);
            startNetwork(page);
            QWebEngineCookieStore* store = profile.cookieStore();
            QSignalSpy added(store, &QWebEngineCookieStore::cookieAdded);
            redw::SecureCookieStore secure(store, file, legacy);
            QVERIFY(secure.restore().isEmpty());
            // As Google sets them: a domain cookie, and a host-only __Host- cookie.
            store->setCookie(cookie("SAPISID", u".youtube.com"_s), QUrl(u"https://www.youtube.com/"_s));
            QNetworkCookie hostOnly = cookie("__Host-GAPS", QString());
            store->setCookie(hostOnly, QUrl(u"https://accounts.google.com/"_s));
            QTRY_COMPARE_WITH_TIMEOUT(added.size(), 2, 10000);
            QList<QNetworkCookie> reported;
            for (const QList<QVariant>& args : std::as_const(added)) {
                reported << args.at(0).value<QNetworkCookie>();
            }
            QVERIFY2(has(reported, "__Host-GAPS", u"accounts.google.com"_s),
                     "Chromium reports host-only cookies with their host as domain");
            secure.flush();
        }
        QVERIFY(QFile::exists(file));
        {
            QFile f(file);
            QVERIFY(f.open(QIODevice::ReadOnly));
            const QByteArray raw = f.readAll();
            QVERIFY(!raw.contains("SAPISID"));
            QVERIFY(!raw.contains("v-SAPISID"));
        }

        QWebEngineProfile fresh;
        QWebEnginePage page(&fresh);
        QSignalSpy added(fresh.cookieStore(), &QWebEngineCookieStore::cookieAdded);
        redw::SecureCookieStore secure(fresh.cookieStore(), file, legacy);
        // Restored before the first load, as in the app: the store queues them until then.
        QCOMPARE(secure.restore().size(), 2);
        startNetwork(page);
        QTRY_COMPARE_WITH_TIMEOUT(added.size(), 2, 10000);
        QList<QNetworkCookie> back;
        for (const QList<QVariant>& args : std::as_const(added)) {
            back << args.at(0).value<QNetworkCookie>();
        }
        QVERIFY(has(back, "SAPISID", u".youtube.com"_s));
        QVERIFY2(has(back, "__Host-GAPS", u"accounts.google.com"_s), "host-only cookie accepted on restore");
        for (const QNetworkCookie& c : std::as_const(back)) {
            QCOMPARE(c.value(), "v-" + c.name());
            QVERIFY(c.isHttpOnly());
            QVERIFY(c.isSecure());
        }
#endif
    }
};

int main(int argc, char* argv[])
{
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QApplication app(argc, argv);
    TestSecureCookieStore test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_secure_cookie_store.moc"
