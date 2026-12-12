// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: Windows toast notifications (port/platform/windows/toast_notifier.cpp).
// The XML and argument round trip are unit-checked; showLiveToast shows a real toast
// and expects no failure. With REDW_TEST_TOAST_CLICK_MS it waits that long for its
// "Show in folder" button to be pressed (by hand or by UI Automation) and checks the
// action comes back.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.UI.Notifications.h>

#include "windows/toast_notifier.h"

#include <QGuiApplication>
#include <QSignalSpy>
#include <QTest>
#include <QtEnvironmentVariables>

using namespace Qt::StringLiterals;
using namespace red::platform::windows_;

class TestWindowsToast : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void xmlEscapesAndCarriesIds();
    void argumentsRoundTrip();
    void showLiveToast();
};

void TestWindowsToast::xmlEscapesAndCarriesIds()
{
    red::core::Notification n;
    n.title = u"Done: <Tom & Jerry>"_s;
    n.body = u"\"quoted\""_s;
    n.actions = {{u"open-folder"_s, u"Show in folder"_s}};
    const QString xml = toastXml(7, n, {});
    QVERIFY(xml.contains(u"launch=\"id=7\""_s));
    QVERIFY(xml.contains(u"Done: &lt;Tom &amp; Jerry&gt;"_s));
    QVERIFY(xml.contains(u"&quot;quoted&quot;"_s));
    QVERIFY(xml.contains(u"arguments=\"id=7&amp;key=open-folder\""_s));
    QVERIFY(xml.contains(u"<audio silent=\"true\"/>"_s));
}

void TestWindowsToast::argumentsRoundTrip()
{
    ToastArguments a = parseToastArguments(u"id=7&key=open-folder"_s);
    QCOMPARE(a.id, quint64(7));
    QCOMPARE(a.key, u"open-folder"_s);
    a = parseToastArguments(u"id=12"_s);
    QCOMPARE(a.id, quint64(12));
    QVERIFY(a.key.isEmpty());
    QCOMPARE(parseToastArguments(u"dismiss"_s).id, quint64(0));
}

void TestWindowsToast::showLiveToast()
{
    auto notifier = createToastNotifier(nullptr);
    if (!notifier->isAvailable()) {
        QSKIP("notifications are turned off for RedW in Windows settings");
    }
    QSignalSpy failed(notifier.get(), &red::core::INotifier::failed);
    QSignalSpy actions(notifier.get(), &red::core::INotifier::actionInvoked);
    red::core::Notification n;
    n.title = u"RedW test notification"_s;
    n.body = u"Me at the zoo.mp4 finished downloading"_s;
    n.actions = {{u"open-folder"_s, u"Show in folder"_s}};
    notifier->show(42, n);
    QTest::qWait(1500);
    QVERIFY2(failed.isEmpty(), failed.isEmpty() ? "" : qPrintable(failed.first().at(1).toString()));
    // Delivered: Windows keeps it in RedW's notification history (also when Do not
    // disturb holds the banner back).
    bool delivered = false;
    const auto history =
        winrt::Windows::UI::Notifications::ToastNotificationManager::History().GetHistory(kAppUserModelId);
    for (const auto& toast : history) {
        delivered = delivered || (toast.Tag() == L"42" && toast.Group() == L"redw");
    }
    if (!delivered && qEnvironmentVariableIsSet("CI")) {
        QSKIP("the CI session keeps no notification history");
    }
    QVERIFY2(delivered, "the toast is not in RedW's notification history");
    const int wait = qEnvironmentVariableIntValue("REDW_TEST_TOAST_CLICK_MS");
    if (wait > 0) {
        QTRY_VERIFY_WITH_TIMEOUT(!actions.isEmpty(), wait);
        QCOMPARE(actions.first().at(0).toULongLong(), quint64(42));
        QCOMPARE(actions.first().at(1).toString(), u"open-folder"_s);
    }
    notifier->close(42);
}

QTEST_MAIN(TestWindowsToast)
#include "tst_windows_toast.moc"
