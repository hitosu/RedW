// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/watch_list.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;
using redw::WatchList;

class TestWatchList : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void videoIds()
    {
        QCOMPARE(WatchList::videoIdOf(QUrl(u"https://www.youtube.com/watch?v=jNQXAC9IVRw"_s)), u"jNQXAC9IVRw"_s);
        QCOMPARE(WatchList::videoIdOf(QUrl(u"https://youtu.be/jNQXAC9IVRw?t=5"_s)), u"jNQXAC9IVRw"_s);
        QCOMPARE(WatchList::videoIdOf(QUrl(u"https://www.youtube.com/shorts/jNQXAC9IVRw"_s)), u"jNQXAC9IVRw"_s);
        QCOMPARE(WatchList::videoIdOf(QUrl(u"https://music.youtube.com/watch?v=jNQXAC9IVRw"_s)), u"jNQXAC9IVRw"_s);
        QVERIFY(WatchList::videoIdOf(QUrl(u"https://www.youtube.com/playlist?list=PL590L5WQmH8fJ54F369BLDSqIwcs-TCfs"_s)).isEmpty());
        QVERIFY(WatchList::videoIdOf(QUrl(u"https://www.youtube.com/@youtube"_s)).isEmpty());
        QVERIFY(WatchList::videoIdOf(QUrl(u"https://example.com/watch?v=jNQXAC9IVRw"_s)).isEmpty());
    }

    void cleanUrls()
    {
        QCOMPARE(WatchList::cleanUrl(QUrl(u"https://www.youtube.com/watch?v=jNQXAC9IVRw&pp=abc&list=PL1&t=42s&si=x"_s)),
                 QUrl(u"https://www.youtube.com/watch?v=jNQXAC9IVRw&list=PL1&t=42s"_s));
        QCOMPARE(WatchList::cleanUrl(QUrl(u"https://youtu.be/jNQXAC9IVRw?si=x&t=5"_s)),
                 QUrl(u"https://www.youtube.com/watch?v=jNQXAC9IVRw&t=5"_s));
        QCOMPARE(WatchList::cleanUrl(QUrl(u"https://www.youtube.com/shorts/jNQXAC9IVRw?feature=share"_s)),
                 QUrl(u"https://www.youtube.com/shorts/jNQXAC9IVRw"_s));
        QVERIFY(WatchList::cleanUrl(QUrl(u"https://www.youtube.com/"_s)).isEmpty());
    }

    void addRemoveMoveAndKeep()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"watchlist.json"_s);
        {
            WatchList list(file, false);
            QSignalSpy highlight(&list, &WatchList::highlightRequested);
            QVERIFY(list.add(QUrl(u"https://www.youtube.com/watch?v=aaaaaaaaaaa"_s), u"First"_s));
            QVERIFY(list.add(QUrl(u"https://youtu.be/bbbbbbbbbbb"_s)));
            QVERIFY(list.add(QUrl(u"https://www.youtube.com/shorts/ccccccccccc"_s)));
            QVERIFY(!list.add(QUrl(u"https://www.youtube.com/@channel"_s)));
            QCOMPARE(list.rowCount(), 3);
            // Again: not twice, the entry lights up.
            QVERIFY(list.add(QUrl(u"https://www.youtube.com/watch?v=aaaaaaaaaaa&t=3"_s)));
            QCOMPARE(list.rowCount(), 3);
            QCOMPARE(highlight.last().at(0).toInt(), 0);
            QCOMPARE(list.index(0).data().toString(), u"First"_s);

            QVERIFY(list.move(0, 2));
            QCOMPARE(list.index(2).data(WatchList::VideoIdRole).toString(), u"aaaaaaaaaaa"_s);
            QVERIFY(list.move(2, 0));
            QVERIFY(list.move(1, 2));
            QCOMPARE(list.index(1).data(WatchList::VideoIdRole).toString(), u"ccccccccccc"_s);

            // The main view opens one: lit and marked; another page: only the mark stays.
            list.setCurrentUrl(QUrl(u"https://www.youtube.com/watch?v=ccccccccccc"_s));
            QVERIFY(list.index(1).data(WatchList::CurrentRole).toBool());
            QVERIFY(list.index(1).data(WatchList::OpenedRole).toBool());
            list.setCurrentUrl(QUrl(u"https://www.youtube.com/"_s));
            QVERIFY(!list.index(1).data(WatchList::CurrentRole).toBool());
            QVERIFY(list.index(1).data(WatchList::OpenedRole).toBool());

            // Adding the video on screen does not mark it opened.
            list.setCurrentUrl(QUrl(u"https://www.youtube.com/watch?v=ddddddddddd"_s));
            QVERIFY(list.add(QUrl(u"https://www.youtube.com/watch?v=ddddddddddd"_s)));
            QVERIFY(!list.index(3).data(WatchList::OpenedRole).toBool());

            QSignalSpy open(&list, &WatchList::openRequested);
            list.open(0);
            QCOMPARE(open.last().at(0).toUrl(), QUrl(u"https://www.youtube.com/watch?v=aaaaaaaaaaa"_s));

            list.removeAt(3);
            QCOMPARE(list.rowCount(), 3);
        }
        // Back after a restart, in the same order, with the marks.
        WatchList again(file, false);
        QCOMPARE(again.rowCount(), 3);
        QCOMPARE(again.index(0).data(WatchList::VideoIdRole).toString(), u"aaaaaaaaaaa"_s);
        QCOMPARE(again.index(1).data(WatchList::VideoIdRole).toString(), u"ccccccccccc"_s);
        QCOMPARE(again.index(2).data(WatchList::VideoIdRole).toString(), u"bbbbbbbbbbb"_s);
        QCOMPARE(again.index(0).data().toString(), u"First"_s);
        QVERIFY(again.index(1).data(WatchList::OpenedRole).toBool());
        QCOMPARE(again.removeOpened(), 1);
        QCOMPARE(again.rowCount(), 2);
    }

    void anotherWindowsChangeIsFollowed()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"watchlist.json"_s);
        WatchList one(file, false);
        WatchList two(file, false);
        QVERIFY(one.add(QUrl(u"https://www.youtube.com/watch?v=aaaaaaaaaaa"_s)));
        QTRY_COMPARE(two.rowCount(), 1);
    }

    void brokenFileIsAnEmptyList()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"watchlist.json"_s);
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("{ not json");
        f.close();
        WatchList list(file, false);
        QCOMPARE(list.rowCount(), 0);
    }

    void profilesShareOneFile()
    {
        const QString plain = WatchList::defaultFile();
        const QString name = QCoreApplication::applicationName();
        QCoreApplication::setApplicationName(name + u"-work"_s);
        const QString profiled = WatchList::defaultFile();
        QCoreApplication::setApplicationName(name);
        QCOMPARE(profiled, plain);
    }

    void watchPageDetails()
    {
        const QByteArray html =
            R"(<script>var ytInitialPlayerResponse = {"playabilityStatus":{},"videoDetails":{"videoId":"jNQXAC9IVRw",)"
            R"("title":"Me at the zoo","lengthSeconds":"19","channelId":"x","viewCount":"381234567","isLiveContent":false},)"
            R"("microformat":{"playerMicroformatRenderer":{"publishDate":"2005-04-23T20:31:52-07:00"}}};</script>)";
        const redw::VideoDetails d = redw::watchPageDetails(html);
        QCOMPARE(d.seconds, 19);
        QCOMPARE(d.views, 381234567);
        QCOMPARE(d.published, u"2005-04-23"_s);
        QVERIFY(!d.live);
        const redw::VideoDetails none = redw::watchPageDetails("<html>consent</html>");
        QCOMPARE(none.seconds, -1);
        QCOMPARE(none.views, -1);
        QVERIFY(none.published.isEmpty());
    }

    void formats()
    {
        QCOMPARE(redw::formatDuration(19), u"0:19"_s);
        QCOMPARE(redw::formatDuration(754), u"12:34"_s);
        QCOMPARE(redw::formatDuration(3723), u"1:02:03"_s);
        QCOMPARE(redw::formatViews(1), u"1 view"_s);
        QCOMPARE(redw::formatViews(532), u"532 views"_s);
        QCOMPARE(redw::formatViews(1000), u"1K views"_s);
        QCOMPARE(redw::formatViews(1250), u"1.2K views"_s);
        QCOMPARE(redw::formatViews(381234567), u"381M views"_s);
        QCOMPARE(redw::formatViews(1'990'000), u"1.9M views"_s);
        QCOMPARE(redw::formatViews(2'100'000'000), u"2.1B views"_s);
        const QDate now(2026, 12, 12);
        QCOMPARE(redw::formatAge(now, now), u"today"_s);
        QCOMPARE(redw::formatAge(now.addDays(-1), now), u"1 day ago"_s);
        QCOMPARE(redw::formatAge(now.addDays(-15), now), u"2 weeks ago"_s);
        QCOMPARE(redw::formatAge(QDate(2026, 9, 1), now), u"3 months ago"_s);
        QCOMPARE(redw::formatAge(QDate(2005, 4, 23), now), u"21 years ago"_s);
    }

    void detailsAreKept()
    {
        QTemporaryDir dir;
        const QString file = dir.filePath(u"watchlist.json"_s);
        QFile f(file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"version":1,"videos":[{"url":"https://www.youtube.com/watch?v=jNQXAC9IVRw","title":"Zoo",)"
                R"("channel":"jawed","added":1765500000000,"opened":false,)"
                R"("details":{"seconds":19,"views":381234567,"published":"2005-04-23","live":false}}]})");
        f.close();
        WatchList list(file, false);
        const QString tip = list.index(0).data(Qt::ToolTipRole).toString();
        QVERIFY2(tip.contains(u"0:19 · 21 years ago"_s) || tip.contains(u"0:19 · 22 years ago"_s), qPrintable(tip));
        QVERIFY2(!tip.contains(u"views"_s), qPrintable(tip));
        QVERIFY2(tip.contains(u"years ago"_s), qPrintable(tip));
        QVERIFY(list.add(QUrl(u"https://www.youtube.com/watch?v=aaaaaaaaaaa"_s)));
        QFile saved(file);
        QVERIFY(saved.open(QIODevice::ReadOnly));
        QVERIFY(saved.readAll().contains("\"views\": 381234567"));
    }
};

QTEST_GUILESS_MAIN(TestWatchList)
#include "tst_watch_list.moc"
