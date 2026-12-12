// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the crash handler (port/platform/windows/crash_handler_win.cpp). The test
// runs itself as a child that installs the handler and crashes on purpose; the parent
// then reads the report the way the next RedW start does.

#include "platform/crash_handler.h"

#include <QCoreApplication>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdlib>
#include <cwchar>

using namespace Qt::StringLiterals;

class TestWindowsCrash : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void crashIsReported_data();
    void crashIsReported();
};

void TestWindowsCrash::crashIsReported_data()
{
    QTest::addColumn<QString>("kind");
    QTest::addColumn<QString>("expected");
    QTest::newRow("access violation") << u"segv"_s << u"EXCEPTION_ACCESS_VIOLATION"_s;
    QTest::newRow("abort") << u"abort"_s << u"crashed on abort()"_s;
    // Frame 0 must be the faulting function in the C runtime DLL, not the handler.
    QTest::newRow("in a DLL") << u"dll"_s << u"#00 ucrtbase.dll+0x"_s;
    QTest::newRow("stack overflow") << u"overflow"_s << u"EXCEPTION_STACK_OVERFLOW"_s;
}

void TestWindowsCrash::crashIsReported()
{
    QFETCH(QString, kind);
    QFETCH(QString, expected);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString report = dir.filePath(u"last-crash.txt"_s);

    QProcess child;
    child.start(QCoreApplication::applicationFilePath(), {u"--crash"_s, kind, report});
    QVERIFY(child.waitForFinished(30000));
    QVERIFY(child.exitStatus() == QProcess::CrashExit || child.exitCode() != 0);
    QVERIFY2(QFile::exists(report), "no crash report");
    QVERIFY(QFile::exists(dir.filePath(u"last-crash.dmp"_s)));

    red::platform::installCrashHandler(report); // what the next start does
    const QString text = red::platform::lastCrashReport();
    QVERIFY2(text.contains(expected), qPrintable(text));
    QVERIFY(text.contains(u"stack (module+offset):"_s));
    QVERIFY(text.contains(u"tst_windows_crash.exe+0x"_s));
    QVERIFY(text.contains(u"minidump: "_s));
    QVERIFY(!QFile::exists(report)); // read once, then removed
}

#pragma warning(disable : 4717) // recursion on all paths: on purpose
static int recurse(int depth)
{
    volatile char pad[4096];
    pad[0] = static_cast<char>(depth);
    return recurse(depth + 1) + pad[0];
}

int main(int argc, char* argv[])
{
    if (argc == 4 && std::strcmp(argv[1], "--crash") == 0) {
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX); // no WER dialog in tests
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
        QCoreApplication app(argc, argv);
        red::platform::installCrashHandler(QString::fromLocal8Bit(argv[3]));
        if (std::strcmp(argv[2], "abort") == 0) {
            std::abort();
        }
        if (std::strcmp(argv[2], "dll") == 0) {
            size_t (*volatile length)(const wchar_t*) = &wcslen;
            return static_cast<int>(length(nullptr));
        }
        if (std::strcmp(argv[2], "overflow") == 0) {
            return recurse(1);
        }
        volatile int* nowhere = nullptr;
        *nowhere = 42;
        return 0;
    }
    QCoreApplication app(argc, argv);
    TestWindowsCrash test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_windows_crash.moc"
