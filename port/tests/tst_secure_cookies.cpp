// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
#include "redw/secure_cookies.h"

#include <QDateTime>
#include <QTest>
#include <QTimeZone>

using namespace Qt::StringLiterals;
using namespace redw;

class TestSecureCookies : public QObject
{
    Q_OBJECT

private:
    static QList<QNetworkCookie> sample()
    {
        QNetworkCookie domainCookie("SAPISID", "abc/def=");
        domainCookie.setDomain(u".youtube.com"_s);
        domainCookie.setPath(u"/"_s);
        domainCookie.setSecure(true);
        domainCookie.setExpirationDate(QDateTime::fromMSecsSinceEpoch(4102444800000, QTimeZone::UTC));
        domainCookie.setSameSitePolicy(QNetworkCookie::SameSite::None);
        QNetworkCookie hostOnly("__Host-GAPS", "1:xyz");
        hostOnly.setDomain(u"accounts.google.com"_s);
        hostOnly.setPath(u"/"_s);
        hostOnly.setSecure(true);
        hostOnly.setHttpOnly(true);
        hostOnly.setSameSitePolicy(QNetworkCookie::SameSite::Lax);
        hostOnly.setExpirationDate(QDateTime::fromMSecsSinceEpoch(4102444800000, QTimeZone::UTC));
        QNetworkCookie session("YSC", "s");
        session.setDomain(u".youtube.com"_s);
        session.setPath(u"/"_s);
        session.setHttpOnly(true);
        return {domainCookie, hostOnly, session};
    }

private Q_SLOTS:
    void roundTripsEveryAttribute()
    {
        const QList<QNetworkCookie> in = sample();
        const auto out = cookies::deserialize(cookies::serialize(in));
        QVERIFY(out);
        QCOMPARE(out->size(), in.size());
        for (qsizetype i = 0; i < in.size(); ++i) {
            const QNetworkCookie& a = in.at(i);
            const QNetworkCookie& b = out->at(i);
            QCOMPARE(b.name(), a.name());
            QCOMPARE(b.value(), a.value());
            QCOMPARE(b.domain(), a.domain());
            QCOMPARE(b.path(), a.path());
            QCOMPARE(b.isSecure(), a.isSecure());
            QCOMPARE(b.isHttpOnly(), a.isHttpOnly());
            QCOMPARE(b.isSessionCookie(), a.isSessionCookie());
            QCOMPARE(b.sameSitePolicy(), a.sameSitePolicy());
            if (!a.isSessionCookie()) {
                QCOMPARE(b.expirationDate().toMSecsSinceEpoch(), a.expirationDate().toMSecsSinceEpoch());
            }
        }
    }

    void rejectsForeignOrDamagedData()
    {
        QVERIFY(!cookies::deserialize({}));
        QVERIFY(!cookies::deserialize("not a cookie store"));
        QByteArray data = cookies::serialize(sample());
        data.chop(5);
        QVERIFY(!cookies::deserialize(data));
        QVERIFY(cookies::deserialize(cookies::serialize({}))); // empty list is valid
    }

    void hostOnlyCookiesKeepTheirHost()
    {
        const QList<QNetworkCookie> list = sample();
        const QNetworkCookie domainCookie = cookies::forStore(list.at(0));
        QCOMPARE(domainCookie.domain(), u".youtube.com"_s);
        QCOMPARE(cookies::originFor(list.at(0)), QUrl(u"https://youtube.com/"_s));
        const QNetworkCookie hostOnly = cookies::forStore(list.at(1));
        QVERIFY(hostOnly.domain().isEmpty()); // __Host- cookies must not carry a Domain
        QCOMPARE(cookies::originFor(list.at(1)), QUrl(u"https://accounts.google.com/"_s));
    }

    void dropsExpiredCookies()
    {
        QNetworkCookie old("a", "b");
        old.setExpirationDate(QDateTime::currentDateTimeUtc().addDays(-1));
        QVERIFY(cookies::isExpired(old));
        QNetworkCookie session("a", "b");
        QVERIFY(!cookies::isExpired(session));
        QVERIFY(!cookies::isExpired(sample().at(0)));
    }

    void sealsForThisUserOnly()
    {
#ifndef Q_OS_WIN
        QSKIP("DPAPI is Windows-only");
#else
        const QByteArray plain = cookies::serialize(sample());
        const QByteArray sealed = cookies::protect(plain);
        QVERIFY(!sealed.isEmpty());
        QVERIFY(!sealed.contains("abc/def=")); // values are not readable in the file
        QVERIFY(!sealed.contains("SAPISID"));
        const auto opened = cookies::unprotect(sealed);
        QVERIFY(opened);
        QCOMPARE(*opened, plain);
        QByteArray tampered = sealed;
        tampered[tampered.size() / 2] = static_cast<char>(tampered.at(tampered.size() / 2) ^ 0x5a);
        QVERIFY(!cookies::unprotect(tampered));
        QVERIFY(!cookies::unprotect("garbage"));
#endif
    }
};

QTEST_GUILESS_MAIN(TestSecureCookies)
#include "tst_secure_cookies.moc"
