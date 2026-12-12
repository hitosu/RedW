// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/open_link_bar.h"

#include <QTest>

using namespace Qt::StringLiterals;

class TestOpenLink : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void input_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QString>("url");
        QTest::newRow("watch") << u"https://www.youtube.com/watch?v=jNQXAC9IVRw"_s
                               << u"https://www.youtube.com/watch?v=jNQXAC9IVRw"_s;
        QTest::newRow("no scheme") << u"youtube.com/watch?v=jNQXAC9IVRw"_s
                                   << u"https://youtube.com/watch?v=jNQXAC9IVRw"_s;
        QTest::newRow("http") << u"http://youtu.be/jNQXAC9IVRw"_s << u"https://youtu.be/jNQXAC9IVRw"_s;
        QTest::newRow("spaces") << u"  https://music.youtube.com/watch?v=jNQXAC9IVRw \n"_s
                                << u"https://music.youtube.com/watch?v=jNQXAC9IVRw"_s;
        QTest::newRow("bare id") << u"jNQXAC9IVRw"_s << u"https://www.youtube.com/watch?v=jNQXAC9IVRw"_s;
        QTest::newRow("playlist") << u"https://www.youtube.com/playlist?list=PL1"_s
                                  << u"https://www.youtube.com/playlist?list=PL1"_s;
        QTest::newRow("other site") << u"https://example.com/watch?v=jNQXAC9IVRw"_s << QString();
        QTest::newRow("look-alike") << u"https://youtube.com.evil.example/watch"_s << QString();
        QTest::newRow("file") << u"file:///C:/x.html"_s << QString();
        QTest::newRow("words") << u"cat videos"_s << QString();
        QTest::newRow("empty") << u"  "_s << QString();
    }

    void input()
    {
        QFETCH(QString, text);
        QFETCH(QString, url);
        QCOMPARE(redw::youTubeUrlFromInput(text), url);
    }
};

QTEST_GUILESS_MAIN(TestOpenLink)
#include "tst_open_link.moc"
