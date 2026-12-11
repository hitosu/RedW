// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the "Update components" dialog and its overflow-menu entry (port/PORT.md).
// The logic is redw::ComponentUpdater (component_updater.h); this only renders it.

#pragma once

#include "redw/component_updater.h"

#include <QDialog>

class QGridLayout;
class QLabel;
class QMenu;
class QPushButton;

namespace red::core {
class ThemeService;
}

namespace redw {

class UpdateComponentsDialog : public QDialog
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(UpdateComponentsDialog)

public:
    UpdateComponentsDialog(red::services::EngineManager& engine, red::core::ThemeService& theme,
                           QWidget* parent = nullptr);
    ~UpdateComponentsDialog() override = default;

    /// First-run mode: once the check is done, installs whatever is missing without waiting
    /// for the Update button (the minimal package ships without the download tools).
    void startSetup();

protected:
    void showEvent(QShowEvent* event) override;

private:
    struct Row
    {
        ComponentUpdater::Component component;
        QLabel* glyph = nullptr;
        QLabel* installed = nullptr;
        QLabel* latest = nullptr;
        QLabel* status = nullptr;
    };

    void setupUi();
    void addRow(QGridLayout* grid, int line, ComponentUpdater::Component component, const QString& title);
    void refresh();
    void refreshRow(const Row& row);
    [[nodiscard]] QString statusText(ComponentUpdater::Component component,
                                     const ComponentUpdater::Info& info) const;

    ComponentUpdater* m_updater;
    red::core::ThemeService& m_theme;
    QList<Row> m_rows;
    QLabel* m_heading = nullptr;
    QLabel* m_intro = nullptr;
    QPushButton* m_installFfmpeg = nullptr;
    QLabel* m_summary = nullptr;
    QPushButton* m_check = nullptr;
    QPushButton* m_update = nullptr;
    QString m_result;
    bool m_resultIsError = false;
    bool m_checkedOnShow = false;
    bool m_setup = false;
    bool m_setupStarted = false;
};

/// Adds "Update components…" to the main window's overflow menu (Windows only). The action
/// opens UpdateComponentsDialog for \a engine. REDW_DEBUG_OPEN=update-components opens it
/// once the window is up (screenshots; the port's twin of upstream's RED_DEBUG_OPEN).
/// When a download tool is missing and not found on the system (the minimal package, or a
/// deleted engine folder), it also opens the dialog in first-run mode shortly after start.
/// A download tool is neither installed nor found on the system.
[[nodiscard]] bool componentsMissing(const red::services::EngineManager& engine);

void addUpdateComponentsAction(QMenu* menu, red::services::EngineManager& engine,
                               red::core::ThemeService& theme, QWidget* window);

} // namespace redw
