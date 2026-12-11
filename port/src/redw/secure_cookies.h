// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// RedW port: the browser profile's cookies (the YouTube / Google sign-in) kept in a file
// encrypted with Windows DPAPI for the current Windows user, instead of Chromium's plain
// SQLite "Cookies" file. Qt WebEngine on Windows does not encrypt cookie values the way
// Chrome does (no os_crypt), so anyone who copied the profile folder got the session.
//
// How: the profile runs with NoPersistentCookies (Chromium keeps cookies in memory only);
// SecureCookieStore mirrors every cookie through QWebEngineCookieStore's signals, writes
// the encrypted file shortly after each change and on quit, and puts the cookies back into
// the store at start-up. Plain cookie values never reach the disk. A plain "Cookies" file
// left by an older build is imported once, then deleted.
//
// The file only opens for the same Windows user on the same PC: a portable copy taken
// elsewhere starts signed out. Malware running as the same user can still decrypt it
// (as with Chrome).

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QNetworkCookie>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QWebEngineProfile>

#include <optional>

class QWebEngineCookieStore;

namespace red::web {
class CookieExporter;
}

namespace redw {

namespace cookies {
/// Versioned binary form of the cookie list (all attributes Chromium needs back).
[[nodiscard]] QByteArray serialize(const QList<QNetworkCookie>& cookies);
/// nullopt when the data is not a cookie list of a known version.
[[nodiscard]] std::optional<QList<QNetworkCookie>> deserialize(const QByteArray& data);
/// DPAPI, current-user scope; empty on failure (and on non-Windows builds).
[[nodiscard]] QByteArray protect(const QByteArray& plain);
/// nullopt when the data is not ours, was tampered with or belongs to another user/PC.
[[nodiscard]] std::optional<QByteArray> unprotect(const QByteArray& sealed);
/// The cookie as QWebEngineCookieStore::setCookie() needs it, and the origin to pass:
/// host-only cookies ("www.youtube.com", no leading dot; required for __Host- cookies)
/// go in without a domain, from their host's origin.
[[nodiscard]] QNetworkCookie forStore(const QNetworkCookie& cookie);
[[nodiscard]] QUrl originFor(const QNetworkCookie& cookie);
[[nodiscard]] bool isExpired(const QNetworkCookie& cookie);
} // namespace cookies

/// The persistent-cookies policy for the profile: NoPersistentCookies where the encrypted
/// store is used (Windows), \a upstream elsewhere.
[[nodiscard]] QWebEngineProfile::PersistentCookiesPolicy
cookiesPolicy(QWebEngineProfile::PersistentCookiesPolicy upstream);

/// Starts the encrypted store for \a profile (Windows; no-op elsewhere) and seeds
/// \a exporter with the restored cookies, so code that reads cookies during start-up
/// (the YouTube theme cookie) sees them before the store reports them back.
void installSecureCookies(QWebEngineProfile& profile, red::web::CookieExporter& exporter);

class SecureCookieStore : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(SecureCookieStore)

public:
    /// \a filePath: the encrypted file; \a legacyDatabase: Chromium's plain "Cookies"
    /// SQLite file to import once and delete.
    SecureCookieStore(QWebEngineCookieStore* store, QString filePath, QString legacyDatabase,
                      QObject* parent = nullptr);
    ~SecureCookieStore() override;

    /// Reads the file (or imports the legacy database) and puts every unexpired cookie
    /// into the store. Returns what was restored.
    QList<QNetworkCookie> restore();
    /// Writes the encrypted file now if anything changed since the last write.
    void flush();

private:
    static QString keyOf(const QNetworkCookie& cookie);
    void handleAdded(const QNetworkCookie& cookie);
    void handleRemoved(const QNetworkCookie& cookie);
    void scheduleSave();

    QWebEngineCookieStore* m_store = nullptr;
    QString m_filePath;
    QString m_legacyDatabase;
    QHash<QString, QNetworkCookie> m_cookies;
    QTimer m_saveTimer;
    bool m_dirty = false;
};

} // namespace redw
