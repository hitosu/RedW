// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// RedW port shim (port/PORT.md). Stands in for upstream's LicenseService, part of
// the Ktechpit licensing module that a fork must leave out (LICENSING.md). It
// declares only what the GPL code calls: every feature is available, downloads
// are unlimited, and nothing contacts any server. If an upstream merge starts
// calling something new on LicenseService, the build fails here on purpose:
// add the member with the "everything allowed" answer.

#pragma once

#include <QObject>
#include <QString>

namespace red::core {
class Settings;
}

namespace red::services {

class LicenseService : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(LicenseService)

public:
    /// Referenced by the (never shown) download-limit prompt; there is no limit.
    static constexpr int kFreeDownloadsPerDay = 0;

    explicit LicenseService(core::Settings& settings, QObject* parent = nullptr);
    ~LicenseService() override;

    void start() {}

    [[nodiscard]] bool isPro() const { return true; }
    [[nodiscard]] bool hasAccess() const { return true; }
    [[nodiscard]] bool evaluationEnded() const { return false; }
    [[nodiscard]] int evaluationDays() const { return 0; }

    bool checkAccess(const QString& feature)
    {
        Q_UNUSED(feature)
        return true;
    }
    /// -1 = unlimited.
    [[nodiscard]] int downloadsRemainingToday() const { return -1; }
    bool canDownload(int items)
    {
        Q_UNUSED(items)
        return true;
    }
    void spendDownloads(int items) { Q_UNUSED(items) }

Q_SIGNALS:
    void statusChanged();
    void upgradeRequested(const QString& feature);
    void downloadLimitReached(int requested, int remaining);
};

} // namespace red::services
