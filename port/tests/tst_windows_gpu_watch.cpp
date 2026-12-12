// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: GpuStderrWatch on Windows (port/platform/windows/gpu_stderr_watch_win.cpp).
// A flood of context-loss lines on stderr, from this process and from a child that
// inherited the standard handles, raises the storm signal once.

#include "platform/gpu_stderr_watch.h"

#include <QCoreApplication>
#include <QProcess>
#include <QSignalSpy>
#include <QTest>

#include <cstdio>
#include <io.h>

using namespace Qt::StringLiterals;

class TestWindowsGpuWatch : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void stormFromThisProcess();
    void stormFromAChild();
};

void TestWindowsGpuWatch::stormFromThisProcess()
{
    red::platform::GpuStderrWatch watch;
    QVERIFY(watch.install());
    QSignalSpy storm(&watch, &red::platform::GpuStderrWatch::gpuContextLostStorm);
    const char line[] = "[1:2:ERROR:gles2_cmd_decoder.cc] GL context is marked as lost\r\n";
    for (int i = 0; i < 60; ++i) {
        _write(2, line, sizeof line - 1);
    }
    QTRY_COMPARE_WITH_TIMEOUT(storm.size(), 1, 5000);
    for (int i = 0; i < 60; ++i) {
        _write(2, line, sizeof line - 1);
    }
    QTest::qWait(300);
    QCOMPARE(storm.size(), 1); // fires once
}

void TestWindowsGpuWatch::stormFromAChild()
{
    red::platform::GpuStderrWatch watch;
    QVERIFY(watch.install());
    QSignalSpy storm(&watch, &red::platform::GpuStderrWatch::gpuContextLostStorm);
    QProcess child;
    child.setProcessChannelMode(QProcess::ForwardedErrorChannel); // inherits our stderr
    child.start(u"cmd.exe"_s, {u"/d"_s, u"/c"_s,
                               u"for /l %i in (1,1,60) do @echo Failed to create SharedImageStub 1>&2"_s});
    QVERIFY(child.waitForFinished(20000));
    QTRY_COMPARE_WITH_TIMEOUT(storm.size(), 1, 5000);
}

QTEST_GUILESS_MAIN(TestWindowsGpuWatch)
#include "tst_windows_gpu_watch.moc"
