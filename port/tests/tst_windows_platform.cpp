// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the Windows platform backends (port/platform/windows/).

#include "platform/platform_info.h"
#include "platform/screen_inhibitor.h"

#include <QTest>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <powerbase.h>

using namespace Qt::StringLiterals;

class TestWindowsPlatform : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void screenInhibitor();
    void packageType();
};

namespace {
EXECUTION_STATE systemExecutionState()
{
    EXECUTION_STATE state = 0;
    const LONG status = CallNtPowerInformation(SystemExecutionState, nullptr, 0, &state, sizeof state);
    return status == 0 ? state : 0;
}
} // namespace

void TestWindowsPlatform::screenInhibitor()
{
    auto inhibitor = red::platform::ScreenInhibitor::create();
    QVERIFY(!inhibitor->isInhibited());
    inhibitor->setInhibited(true, u"RedW test"_s);
    QVERIFY(inhibitor->isInhibited());
    QVERIFY2(systemExecutionState() & ES_DISPLAY_REQUIRED, "no display-required request is active");
    inhibitor->setInhibited(true, u"again"_s); // idempotent
    QVERIFY(inhibitor->isInhibited());
    inhibitor->setInhibited(false, {});
    QVERIFY(!inhibitor->isInhibited());
}

void TestWindowsPlatform::packageType()
{
    // The test binary has neither the portable marker nor the uninstaller next to it.
    QCOMPARE(red::platform::packageType(), u"native"_s);
    QVERIFY(red::platform::describeHost().contains(u"package: native"_s));
    QVERIFY(red::platform::describeHost().contains(u"Windows"_s));
}

QTEST_GUILESS_MAIN(TestWindowsPlatform)
#include "tst_windows_platform.moc"
