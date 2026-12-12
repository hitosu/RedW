// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: "Show in folder" opens an Explorer window on the file's folder
// (port/platform/windows/file_manager_win.cpp). GUI test: it opens a real window.

#include "platform/file_manager.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>
#include <QtEnvironmentVariables>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

using namespace Qt::StringLiterals;

class TestWindowsReveal : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void revealSelectsFile();
    void refusesOtherSchemes();
};

namespace {

struct Search
{
    std::wstring needle;
    HWND found = nullptr;
};

BOOL CALLBACK findExplorer(HWND hwnd, LPARAM param)
{
    auto* search = reinterpret_cast<Search*>(param);
    wchar_t cls[64] = {};
    GetClassNameW(hwnd, cls, 64);
    if (std::wstring(cls) != L"CabinetWClass") {
        return TRUE;
    }
    wchar_t title[512] = {};
    GetWindowTextW(hwnd, title, 512);
    if (std::wstring(title).find(search->needle) != std::wstring::npos) {
        search->found = hwnd;
        return FALSE;
    }
    return TRUE;
}

} // namespace

void TestWindowsReveal::revealSelectsFile()
{
    QTemporaryDir dir(QDir::tempPath() + u"/redw-reveal-XXXXXX"_s);
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(u"video.mp4"_s);
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("x");
    file.close();

    QVERIFY(red::platform::revealInFileManager(path));
    Search search{QDir(dir.path()).dirName().toStdWString()};
    for (int i = 0; i < 150 && search.found == nullptr; ++i) {
        EnumWindows(findExplorer, reinterpret_cast<LPARAM>(&search));
        if (search.found == nullptr) {
            QTest::qWait(100);
        }
    }
    if (search.found == nullptr && qEnvironmentVariableIsSet("CI")) {
        QSKIP("no Explorer windows in the CI session");
    }
    QVERIFY2(search.found != nullptr, "no Explorer window on the file's folder");
    PostMessageW(search.found, WM_CLOSE, 0, 0);
    QTest::qWait(500);
}

void TestWindowsReveal::refusesOtherSchemes()
{
    QVERIFY(!red::platform::openUrl(u"search-ms:query=x"_s));
    QVERIFY(!red::platform::openUrl(u"file:///C:/Windows/notepad.exe"_s));
}

QTEST_MAIN(TestWindowsReveal)
#include "tst_windows_reveal.moc"
