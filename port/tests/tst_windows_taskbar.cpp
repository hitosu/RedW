// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: taskbar progress (port/platform/windows/taskbar_progress_win.cpp). GUI test:
// a real window gets a taskbar button with progress, then loses it. REDW_TEST_HOLD_MS
// keeps the 40% state on screen that long, for a look at the taskbar.

#include "platform/taskbar_progress.h"

#include <QTest>
#include <QWindow>
#include <QtEnvironmentVariables>

class TestWindowsTaskbar : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void progressOnTheMainWindow();
};

void TestWindowsTaskbar::progressOnTheMainWindow()
{
    QWindow window;
    window.setObjectName(QStringLiteral("red::ui::MainWindowClassWindow"));
    window.setTitle(QStringLiteral("RedW taskbar test"));
    window.resize(320, 200);
    window.show();
    QVERIFY(QTest::qWaitForWindowExposed(&window));

    auto progress = red::platform::TaskbarProgress::create(QStringLiteral("red"));
    progress->setProgress(0.1);
    progress->setProgress(0.4);
    progress->setProgress(0.4); // unchanged: no call
    const int hold = qEnvironmentVariableIntValue("REDW_TEST_HOLD_MS");
    if (hold > 0) {
        QTest::qWait(hold);
    }
    progress->setProgress(1.5); // clamped
    progress->clear();
    progress->clear();
    progress.reset();
}

QTEST_MAIN(TestWindowsTaskbar)
#include "tst_windows_taskbar.moc"
