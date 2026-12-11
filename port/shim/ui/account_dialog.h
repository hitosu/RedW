// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

// RedW port shim (port/PORT.md). Upstream's "Account & licence" dialog is part of
// the licensing module. The menu entry stays (it is wired in main_window.cpp,
// which the port leaves untouched), and opens this note about the build instead.

#pragma once

#include <QDialog>

namespace red::core {
class ThemeService;
}
namespace red::services {
class LicenseService;
}

namespace red::ui {

class AccountDialog : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(AccountDialog)

public:
    AccountDialog(services::LicenseService& license, const core::ThemeService& theme,
                  QWidget* parent = nullptr);
    ~AccountDialog() override = default;

    void highlightPurchase() {}
    void showPlans() {}
};

} // namespace red::ui
