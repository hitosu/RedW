// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: see toast_notifier.h. Toasts come from ToastNotificationManager with
// RedW's AppUserModelID; clicks and buttons arrive through the toast's Activated event
// while RedW runs (no COM activator: a toast clicked after RedW quit does nothing).
// Events arrive on worker threads and are posted to the notifier's thread.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winrt/Windows.Data.Xml.Dom.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.UI.Notifications.h>

#include "platform/logging.h"
#include "windows/toast_notifier.h"

#include <QCoreApplication>
#include <QMetaObject>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>
#include <QDateTime>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

#include <memory>
#include <mutex>

using namespace Qt::StringLiterals;
namespace wun = winrt::Windows::UI::Notifications;
namespace wxd = winrt::Windows::Data::Xml::Dom;

namespace red::platform::windows_ {

namespace {

QString escaped(const QString& text)
{
    return text.toHtmlEscaped();
}

/// What WinRT event handlers post to. They run on worker threads and may still be running
/// while the notifier is destroyed; the destructor clears `object` under the mutex first,
/// so a handler either posts to a live object or not at all (a posted call to an object
/// deleted later is dropped by Qt).
struct EventTarget
{
    std::mutex mutex;
    QObject* object = nullptr;
};

QString notificationDir()
{
    return redw::writableLocation(QStandardPaths::CacheLocation) + u"/notifications"_s;
}

/// Registers RedW's AppUserModelID for this user (display name and icon); rewritten
/// when the icon path moved (a portable copy run from another folder).
bool registerAppUserModelId()
{
    const QString key = u"HKEY_CURRENT_USER\\Software\\Classes\\AppUserModelId\\"_s +
                        QString::fromWCharArray(kAppUserModelId);
    QSettings reg(key, QSettings::NativeFormat);
    QString iconPath;
    const QIcon icon = QGuiApplication::windowIcon();
    if (!icon.isNull() && QDir().mkpath(notificationDir())) {
        iconPath = QDir::toNativeSeparators(notificationDir() + u"/app-icon.png"_s);
        if (!QFileInfo::exists(iconPath)) {
            icon.pixmap(256, 256).save(iconPath, "PNG");
        }
    }
    if (reg.value(u"DisplayName"_s).toString() != u"RedW"_s) {
        reg.setValue(u"DisplayName"_s, u"RedW"_s);
    }
    if (!iconPath.isEmpty() && reg.value(u"IconUri"_s).toString() != iconPath) {
        reg.setValue(u"IconUri"_s, iconPath);
    }
    reg.sync();
    return reg.status() == QSettings::NoError;
}

class ToastNotifier : public core::INotifier
{
public:
    explicit ToastNotifier(QObject* parent)
        : core::INotifier(parent)
        , m_target(std::make_shared<EventTarget>())
    {
        m_target->object = this;
        removeStaleImages();
        try {
            m_registered = registerAppUserModelId();
            m_notifier = wun::ToastNotificationManager::CreateToastNotifier(kAppUserModelId);
            m_available = true;
            try {
                // Unpackaged apps registered only in the registry get "Element not found"
                // here, yet their toasts show: only a definite "off" counts.
                m_available = m_notifier.Setting() == wun::NotificationSetting::Enabled;
            } catch (const winrt::hresult_error&) {
            }
            qCInfo(lcPlatform) << "toast notifications:" << (m_available ? "enabled" : "disabled by Windows settings")
                               << (m_registered ? "" : "(registration failed)");
        } catch (const winrt::hresult_error& e) {
            qCWarning(lcPlatform) << "toast notifications unavailable:" << QString::fromWCharArray(e.message().c_str());
            m_notifier = nullptr;
        }
    }

    ~ToastNotifier() override
    {
        {
            const std::lock_guard lock(m_target->mutex);
            m_target->object = nullptr;
        }
        for (auto it = m_toasts.begin(); it != m_toasts.end(); ++it) {
            revoke(it.value());
            if (!it->imagePath.isEmpty()) {
                QFile::remove(it->imagePath);
            }
        }
    }

    [[nodiscard]] QString name() const override { return u"Windows notifications"_s; }

    [[nodiscard]] bool isAvailable() const override { return m_notifier != nullptr && m_available; }

    void show(quint64 id, const core::Notification& notification) override
    {
        if (!m_notifier) {
            Q_EMIT failed(id, u"toast notifications unavailable"_s);
            return;
        }
        QString imagePath;
        if (!notification.image.isNull() && QDir().mkpath(notificationDir())) {
            // Per run: ids restart at 1, and an older toast in the notification centre
            // still points at its own picture.
            imagePath = QDir::toNativeSeparators(
                notificationDir() + u"/%1-%2.png"_s.arg(QCoreApplication::applicationPid()).arg(id));
            if (!notification.image.save(imagePath, "PNG")) {
                imagePath.clear();
            }
        }
        try {
            wxd::XmlDocument xml;
            xml.LoadXml(winrt::hstring(toastXml(id, notification, imagePath).toStdWString()));
            Entry entry{wun::ToastNotification(xml), {}, {}, {}, imagePath};
            entry.toast.Tag(winrt::hstring(QString::number(id).toStdWString()));
            entry.toast.Group(L"redw");
            if (notification.timeoutMs > 0) {
                entry.toast.ExpirationTime(winrt::clock::now() + std::chrono::milliseconds(notification.timeoutMs) +
                                           std::chrono::seconds(30));
            }
            const std::shared_ptr<EventTarget> self = m_target;
            entry.activated = entry.toast.Activated([self](const wun::ToastNotification&,
                                                           const winrt::Windows::Foundation::IInspectable& args) {
                const auto activated = args.try_as<wun::ToastActivatedEventArgs>();
                const QString arguments =
                    activated ? QString::fromWCharArray(activated.Arguments().c_str()) : QString();
                post(self, [arguments](ToastNotifier* n) { n->handleActivated(arguments); });
            });
            entry.dismissed = entry.toast.Dismissed(
                [self, id](const wun::ToastNotification&, const wun::ToastDismissedEventArgs& args) {
                    // Hidden by Windows into the notification centre: still clickable there.
                    if (args.Reason() == wun::ToastDismissalReason::TimedOut) {
                        return;
                    }
                    post(self, [id](ToastNotifier* n) { n->finish(id, true); });
                });
            entry.failed = entry.toast.Failed(
                [self, id](const wun::ToastNotification&, const wun::ToastFailedEventArgs& args) {
                    const QString reason = u"toast failed: 0x%1"_s.arg(
                        static_cast<quint32>(args.ErrorCode().value), 8, 16, QLatin1Char('0'));
                    post(self, [id, reason](ToastNotifier* n) {
                        n->finish(id, false);
                        Q_EMIT n->failed(id, reason);
                    });
                });
            m_toasts.insert(id, entry);
            m_notifier.Show(entry.toast);
        } catch (const winrt::hresult_error& e) {
            finish(id, false);
            Q_EMIT failed(id, QString::fromWCharArray(e.message().c_str()));
        }
    }

    void close(quint64 id) override
    {
        const auto it = m_toasts.find(id);
        if (it == m_toasts.end()) {
            return;
        }
        try {
            m_notifier.Hide(it->toast);
        } catch (const winrt::hresult_error&) {
        }
        finish(id, false);
    }

private:
    struct Entry
    {
        wun::ToastNotification toast{nullptr};
        winrt::event_token activated;
        winrt::event_token dismissed;
        winrt::event_token failed;
        QString imagePath;
    };

    template<typename F>
    static void post(const std::shared_ptr<EventTarget>& target, F&& f)
    {
        const std::lock_guard lock(target->mutex);
        if (target->object == nullptr) {
            return;
        }
        auto* notifier = static_cast<ToastNotifier*>(target->object);
        QMetaObject::invokeMethod(
            notifier, [notifier, f = std::forward<F>(f)] { f(notifier); }, Qt::QueuedConnection);
    }

    /// Thumbnails left by earlier runs (a day old: the notification centre may still show
    /// a recent one).
    static void removeStaleImages()
    {
        QDir dir(notificationDir());
        const QDateTime cutoff = QDateTime::currentDateTime().addDays(-1);
        const auto files = dir.entryInfoList({u"*-*.png"_s}, QDir::Files);
        for (const QFileInfo& file : files) {
            if (file.lastModified() < cutoff) {
                QFile::remove(file.absoluteFilePath());
            }
        }
    }

    void handleActivated(const QString& arguments)
    {
        const ToastArguments parsed = parseToastArguments(arguments);
        if (!m_toasts.contains(parsed.id)) {
            return; // not ours, or already gone
        }
        if (parsed.key.isEmpty()) {
            Q_EMIT activated(parsed.id);
        } else {
            Q_EMIT actionInvoked(parsed.id, parsed.key);
        }
        finish(parsed.id, true);
    }

    void finish(quint64 id, bool emitClosed)
    {
        const auto it = m_toasts.find(id);
        if (it == m_toasts.end()) {
            return;
        }
        revoke(it.value());
        if (!it->imagePath.isEmpty()) {
            QFile::remove(it->imagePath);
        }
        m_toasts.erase(it);
        if (emitClosed) {
            Q_EMIT closed(id);
        }
    }

    static void revoke(Entry& entry)
    {
        try {
            entry.toast.Activated(entry.activated);
            entry.toast.Dismissed(entry.dismissed);
            entry.toast.Failed(entry.failed);
        } catch (const winrt::hresult_error&) {
        }
    }

    std::shared_ptr<EventTarget> m_target;
    wun::ToastNotifier m_notifier{nullptr};
    QHash<quint64, Entry> m_toasts;
    bool m_available = false;
    bool m_registered = false;
};

} // namespace

QString toastXml(quint64 id, const core::Notification& n, const QString& imagePath)
{
    QString xml = u"<toast launch=\"id=%1\"%2><visual><binding template=\"ToastGeneric\">"_s.arg(id).arg(
        n.timeoutMs == 0 ? u" scenario=\"reminder\""_s : QString());
    xml += u"<text>%1</text>"_s.arg(escaped(n.title));
    if (!n.body.isEmpty()) {
        xml += u"<text>%1</text>"_s.arg(escaped(n.body));
    }
    if (!imagePath.isEmpty()) {
        xml += u"<image placement=\"appLogoOverride\" src=\"%1\"/>"_s.arg(
            escaped(QUrl::fromLocalFile(imagePath).toString()));
    }
    xml += u"</binding></visual>"_s;
    if (!n.actions.isEmpty() || n.timeoutMs == 0) {
        xml += u"<actions>"_s;
        for (const core::NotificationAction& action : n.actions) {
            xml += u"<action content=\"%1\" arguments=\"%2\"/>"_s.arg(
                escaped(action.label), escaped(u"id=%1&key=%2"_s.arg(id).arg(action.key)));
        }
        if (n.actions.isEmpty()) { // a reminder needs a button to be dismissable
            xml += u"<action activationType=\"system\" arguments=\"dismiss\" content=\"\"/>"_s;
        }
        xml += u"</actions>"_s;
    }
    xml += n.sound ? u"<audio src=\"ms-winsoundevent:Notification.Default\"/>"_s
                   : u"<audio silent=\"true\"/>"_s;
    xml += u"</toast>"_s;
    return xml;
}

ToastArguments parseToastArguments(const QString& arguments)
{
    const QUrlQuery query(arguments);
    ToastArguments parsed;
    parsed.id = query.queryItemValue(u"id"_s).toULongLong();
    parsed.key = query.queryItemValue(u"key"_s, QUrl::FullyDecoded);
    return parsed;
}

std::unique_ptr<core::INotifier> createToastNotifier(QObject* parent)
{
    return std::make_unique<ToastNotifier>(parent);
}

} // namespace red::platform::windows_
