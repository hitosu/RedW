// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the pure parts of redw::ComponentUpdater (port/src/redw/component_updater.h).

#include "redw/component_updater.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

bool writeFile(const QString& path, const QByteArray& data)
{
    QFile file(path);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
}

QByteArray readFile(const QString& path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

} // namespace

class TestComponentUpdater : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void picksNewestFfmpegReleaseBuild()
    {
        const QByteArray sums = "aa  ffmpeg-master-latest-win64-gpl-shared.zip\n"
                                "bb  ffmpeg-n7.1-latest-win64-gpl-shared-7.1.zip\n"
                                "cc  ffmpeg-n10.0-latest-win64-gpl-7.1.zip\n"
                                "dd *ffmpeg-n8.10-latest-win64-gpl-shared-8.10.zip\n"
                                "ee  ffmpeg-n8.2-latest-win64-gpl-shared-8.2.zip\n"
                                "ff  ffmpeg-n9.0-latest-win64-gpl-shared-9.1.zip\n"
                                "gg  ffmpeg-n8.0-latest-linux64-gpl-shared-8.0.tar.xz\n";
        QCOMPARE(redw::newestFfmpegAsset(sums), u"ffmpeg-n8.10-latest-win64-gpl-shared-8.10.zip"_s);
        QVERIFY(redw::newestFfmpegAsset("nothing here\n").isEmpty());
    }

    void readsChecksums()
    {
        const QString hex(64, u'A');
        const QByteArray sums = hex.toLatin1() + "  a.zip\n" + QString(64, u'b').toLatin1() + " *b.zip\n";
        QCOMPARE(redw::sha256FromSums(sums, u"a.zip"_s), hex.toLower());
        QCOMPARE(redw::sha256FromSums(sums, u"b.zip"_s), QString(64, u'b'));
        QVERIFY(redw::sha256FromSums(sums, u"c.zip"_s).isEmpty());
    }

    void readsReleaseDigest()
    {
        // (No raw string literals here: moc's parser misreads them.)
        const QByteArray json =
            "{\"tag_name\":\"v0.18.0\",\"assets\":["
            "{\"name\":\"qjs-linux-x86_64\",\"browser_download_url\":\"https://example.invalid/linux\","
            "\"digest\":\"sha256:" + QByteArray(64, '1') + "\"},"
            "{\"name\":\"qjs-windows-x86_64.exe\",\"browser_download_url\":\"https://example.invalid/win\","
            "\"digest\":\"sha256:FF03" + QByteArray(60, '0') + "\"}]}";
        const redw::ReleaseAsset a = redw::releaseAssetFromJson(json, u"qjs-windows-x86_64.exe"_s);
        QCOMPARE(a.tag, u"v0.18.0"_s);
        QCOMPARE(a.url, QUrl(u"https://example.invalid/win"_s));
        QCOMPARE(a.sha256, u"ff03"_s + QString(60, u'0'));

        const QByteArray noDigest =
            "{\"tag_name\":\"v1\",\"assets\":[{\"name\":\"x.exe\",\"browser_download_url\":\"u\"}]}";
        QVERIFY(redw::releaseAssetFromJson(noDigest, u"x.exe"_s).sha256.isEmpty());
        QVERIFY(redw::releaseAssetFromJson("not json", u"x.exe"_s).tag.isEmpty());
    }

    void labelsFfmpegVersions()
    {
        QCOMPARE(redw::ffmpegVersionLabel(u"ffmpeg-n9.1-latest-win64-gpl-shared-9.1.zip"_s), u"n9.1"_s);
        QCOMPARE(redw::ffmpegVersionLabel(u"custom"_s), u"custom"_s);
    }

    void hashesFiles()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(u"f"_s);
        QVERIFY(writeFile(path, "abc"));
        QCOMPARE(redw::sha256OfFile(path), u"ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"_s);
        QVERIFY(redw::sha256OfFile(dir.filePath(u"missing"_s)).isEmpty());
    }

    void replacesFilesInPlace()
    {
        QTemporaryDir dir;
        const QString newA = dir.filePath(u"new-a"_s);
        const QString newB = dir.filePath(u"new-b"_s);
        const QString a = dir.filePath(u"a.exe"_s);
        const QString b = dir.filePath(u"b.dll"_s);
        QVERIFY(writeFile(newA, "A2"));
        QVERIFY(writeFile(newB, "B2"));
        QVERIFY(writeFile(a, "A1")); // b.dll is new
        QVERIFY(!redw::isFileInUse(a));
        QVERIFY(!redw::isFileInUse(dir.filePath(u"missing"_s)));
        QVERIFY(redw::replaceFiles({{newA, a}, {newB, b}}).isEmpty());
        QCOMPARE(readFile(a), QByteArray("A2"));
        QCOMPARE(readFile(b), QByteArray("B2"));
        QVERIFY(!QFile::exists(a + u".old"_s));
        QVERIFY(!QFile::exists(a + u".new"_s));
    }

    void keepsOldFilesWhenASourceIsMissing()
    {
        QTemporaryDir dir;
        const QString a = dir.filePath(u"a.exe"_s);
        const QString newA = dir.filePath(u"new-a"_s);
        QVERIFY(writeFile(a, "A1"));
        QVERIFY(writeFile(newA, "A2"));
        QVERIFY(!redw::replaceFiles({{newA, a}, {dir.filePath(u"missing"_s), dir.filePath(u"b.dll"_s)}})
                     .isEmpty());
        QCOMPARE(readFile(a), QByteArray("A1"));
        QVERIFY(!QFile::exists(a + u".new"_s));
        QVERIFY(!QFile::exists(dir.filePath(u"b.dll"_s)));
    }
};

QTEST_GUILESS_MAIN(TestComponentUpdater)
#include "tst_component_updater.moc"
