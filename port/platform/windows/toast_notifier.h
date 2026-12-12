// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: Windows toast notifications (port/PORT.md, "Status and roadmap"), returned
// by createPlatformNotifier() on Windows.

#pragma once

#include "core/notifications/notification.h"

#include <memory>

namespace red::platform::windows_ {

/// The AppUserModelID toasts are shown under. Windows shows a toast from an unpackaged
/// app only for an AUMID it knows: RedW registers it per user under
/// HKCU\Software\Classes\AppUserModelId\RedW (display name and icon), as the
/// Windows App SDK does for unpackaged apps; the installer removes it on uninstall.
inline constexpr wchar_t kAppUserModelId[] = L"RedW";

[[nodiscard]] std::unique_ptr<core::INotifier> createToastNotifier(QObject* parent);

/// The toast XML for a notification: launch and action arguments carry the id and key
/// ("id=7" / "id=7&key=open-folder"); \a imagePath (may be empty) is the thumbnail.
[[nodiscard]] QString toastXml(quint64 id, const core::Notification& notification, const QString& imagePath);

/// Parses "id=7&key=open-folder" back; key is empty for the toast body.
struct ToastArguments
{
    quint64 id = 0;
    QString key;
};
[[nodiscard]] ToastArguments parseToastArguments(const QString& arguments);

} // namespace red::platform::windows_
