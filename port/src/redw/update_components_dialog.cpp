// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: see update_components_dialog.h and port/PORT.md ("Updating components").

#include "redw/update_components_dialog.h"

#include "core/downloads/engine_spec.h"
#include "core/theme/theme_service.h"
#include "services/engine_manager.h"
#include "ui/icons.h"
#include "ui/red_style.h"

#include <QAction>
#include <QDir>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>
#include <QtEnvironmentVariables>

#include <algorithm>
#include <memory>

using namespace Qt::StringLiterals;

namespace redw {

using Component = ComponentUpdater::Component;
using Phase = ComponentUpdater::Phase;

UpdateComponentsDialog::UpdateComponentsDialog(red::services::EngineManager& engine,
                                               red::core::ThemeService& theme, QWidget* parent)
    : QDialog(parent)
    , m_updater(new ComponentUpdater(engine, this))
    , m_theme(theme)
{
    setWindowTitle(tr("Update components"));
    setMinimumWidth(640);
    setupUi();
    connect(m_updater, &ComponentUpdater::changed, this, &UpdateComponentsDialog::refresh);
    connect(m_updater, &ComponentUpdater::finished, this, [this](const QString& error) {
        m_resultIsError = !error.isEmpty();
        m_result = m_resultIsError ? error
                   : m_setup       ? tr("Setup finished. RedW is ready to download.")
                                   : tr("Update finished. RedW uses the new versions from now on.");
        refresh();
    });
    refresh();
}

void UpdateComponentsDialog::startSetup()
{
    m_setup = true;
    setWindowTitle(tr("Set up downloads"));
    m_heading->setText(tr("Set up downloads"));
    m_intro->setText(tr("RedW needs a few tools to download videos. It uses the ones already installed on "
                        "this computer and downloads the rest into %1.")
                         .arg(QDir::toNativeSeparators(red::core::engineDirectory())));
    refresh();
}

void UpdateComponentsDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
    if (!m_checkedOnShow) {
        m_checkedOnShow = true;
        m_updater->check();
    }
}

void UpdateComponentsDialog::addRow(QGridLayout* grid, int line, Component component, const QString& title)
{
    Row row{component};
    row.glyph = new QLabel(this);
    row.glyph->setFixedSize(20, 20);
    grid->addWidget(row.glyph, line, 0);
    auto* name = new QLabel(title, this);
    QFont f = name->font();
    f.setWeight(QFont::DemiBold);
    name->setFont(f);
    grid->addWidget(name, line, 1);
    row.installed = new QLabel(this);
    row.installed->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(row.installed, line, 2);
    row.latest = new QLabel(this);
    row.latest->setTextInteractionFlags(Qt::TextSelectableByMouse);
    grid->addWidget(row.latest, line, 3);
    row.status = new QLabel(this);
    row.status->setProperty("redMuted", true);
    row.status->setWordWrap(true);
    row.status->setMinimumWidth(180);
    grid->addWidget(row.status, line, 4);
    m_rows.append(row);
}

void UpdateComponentsDialog::setupUi()
{
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(24, 22, 24, 18);
    root->setSpacing(12);
    auto* heading = m_heading = new QLabel(tr("Update components"), this);
    heading->setProperty("redHeading", true);
    root->addWidget(heading);
    auto* intro = m_intro = new QLabel(tr("The tools RedW downloads with, kept in %1. Updates replace them in place.")
                                 .arg(QDir::toNativeSeparators(red::core::engineDirectory())),
                             this);
    intro->setProperty("redMuted", true);
    intro->setWordWrap(true);
    root->addWidget(intro);

    auto* card = new QFrame(this);
    card->setProperty("redCard", true);
    auto* grid = new QGridLayout(card);
    grid->setContentsMargins(16, 14, 16, 14);
    grid->setHorizontalSpacing(14);
    grid->setVerticalSpacing(10);
    const QStringList headers{tr("Installed"), tr("Latest"), tr("Status")};
    for (int i = 0; i < headers.size(); ++i) {
        auto* label = new QLabel(headers.at(i), card);
        label->setProperty("redMuted", true);
        grid->addWidget(label, 0, i + 2);
    }
    addRow(grid, 1, Component::YtDlp, tr("Download engine (yt-dlp)"));
    addRow(grid, 2, Component::QuickJs, tr("JavaScript runtime (QuickJS)"));
    addRow(grid, 3, Component::Ffmpeg, tr("Media converter (FFmpeg)"));
    grid->setColumnStretch(4, 1);
    m_installFfmpeg = new QPushButton(tr("Install bundled copy"), card);
    m_installFfmpeg->setToolTip(tr("Installs RedW's own FFmpeg next to the download engine; "
                                   "RedW then uses it instead of the system's."));
    connect(m_installFfmpeg, &QPushButton::clicked, this, [this] {
        m_result.clear();
        m_updater->installBundledFfmpeg();
    });
    grid->addWidget(m_installFfmpeg, 4, 4, Qt::AlignLeft);
    root->addWidget(card);

    m_summary = new QLabel(this);
    m_summary->setWordWrap(true);
    root->addWidget(m_summary);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch(1);
    auto* close = new QPushButton(tr("Close"), this);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    buttons->addWidget(close);
    m_check = new QPushButton(tr("Check again"), this);
    connect(m_check, &QPushButton::clicked, this, [this] {
        m_result.clear();
        m_updater->check();
    });
    buttons->addWidget(m_check);
    m_update = new QPushButton(tr("Update"), this);
    m_update->setProperty("redPrimary", true);
    m_update->setDefault(true);
    connect(m_update, &QPushButton::clicked, this, [this] {
        m_result.clear();
        m_updater->updateAll();
    });
    buttons->addWidget(m_update);
    root->addLayout(buttons);
}

QString UpdateComponentsDialog::statusText(Component component, const ComponentUpdater::Info& info) const
{
    switch (info.phase) {
    case Phase::Unknown:
        return {};
    case Phase::Checking:
        return tr("checking…");
    case Phase::UpToDate:
        return tr("up to date");
    case Phase::UpdateAvailable:
        return info.installed.isEmpty() ? tr("not installed; can be installed") : tr("update available");
    case Phase::External: {
        const QString path = QDir::toNativeSeparators(info.path);
        if (component == Component::YtDlp) {
            return tr("managed by the system (%1)").arg(path);
        }
        if (component == Component::Ffmpeg) {
            return tr("system ffmpeg (%1)").arg(path);
        }
        return tr("system %1 (%2)").arg(info.installed, path);
    }
    case Phase::Updating:
        return info.progress >= 0 ? u"%1 %2%"_s.arg(info.message).arg(qRound(info.progress * 100))
                                  : (info.message.isEmpty() ? tr("updating…") : info.message);
    case Phase::Failed:
        return info.message;
    }
    return {};
}

void UpdateComponentsDialog::refreshRow(const Row& row)
{
    const red::ui::Tokens t = red::ui::Tokens::forScheme(m_theme.isDark());
    const ComponentUpdater::Info info = m_updater->info(row.component);
    const bool ffmpeg = row.component == Component::Ffmpeg;
    const auto version = [ffmpeg](const QString& v) { return ffmpeg ? ffmpegVersionLabel(v) : v; };
    row.installed->setText(info.phase == Phase::External ? tr("system")
                           : info.installed.isEmpty()     ? tr("not installed")
                                                          : version(info.installed));
    row.installed->setToolTip(info.installed);
    row.latest->setText(info.latest.isEmpty() ? u"—"_s : version(info.latest));
    row.latest->setToolTip(info.latest);
    row.status->setText(statusText(row.component, info));
    row.status->setStyleSheet(info.phase == Phase::Failed ? u"color:%1;"_s.arg(t.danger.name()) : QString());

    QString glyph;
    QColor color;
    switch (info.phase) {
    case Phase::UpToDate:
    case Phase::External:
        glyph = u"check"_s;
        color = t.success;
        break;
    case Phase::Checking:
    case Phase::Updating:
        glyph = u"reload"_s;
        color = t.link;
        break;
    case Phase::UpdateAvailable:
        glyph = u"download"_s;
        color = t.warning;
        break;
    case Phase::Failed:
        glyph = u"warning"_s;
        color = t.danger;
        break;
    case Phase::Unknown:
        break;
    }
    row.glyph->setPixmap(glyph.isEmpty() ? QPixmap()
                                         : red::ui::icons::pixmap(glyph, color, 20, devicePixelRatioF()));
}

void UpdateComponentsDialog::refresh()
{
    for (const Row& row : std::as_const(m_rows)) {
        refreshRow(row);
    }
    const bool busy = m_updater->isBusy();
    m_installFfmpeg->setVisible(m_updater->canInstallBundledFfmpeg());
    m_installFfmpeg->setEnabled(!busy);
    m_check->setEnabled(!busy);
    m_update->setEnabled(!busy && m_updater->hasUpdates());

    const red::ui::Tokens t = red::ui::Tokens::forScheme(m_theme.isDark());
    QString summary = m_result;
    bool error = m_resultIsError && !m_result.isEmpty();
    if (summary.isEmpty() && !busy) {
        summary = m_updater->hasUpdates() ? tr("Updates are available.") : QString();
    }
    if (m_setup && !m_setupStarted && !busy) {
        const bool checked = std::all_of(m_rows.cbegin(), m_rows.cend(), [this](const Row& row) {
            const Phase p = m_updater->info(row.component).phase;
            return p != Phase::Unknown && p != Phase::Checking;
        });
        if (checked) {
            m_setupStarted = true;
            if (m_updater->hasUpdates()) {
                QTimer::singleShot(0, this, [this] {
                    m_result.clear();
                    m_updater->updateAll();
                });
            }
        }
    }
    m_summary->setText(summary);
    m_summary->setVisible(!summary.isEmpty());
    m_summary->setStyleSheet(error ? u"color:%1;"_s.arg(t.danger.name()) : QString());
    m_summary->setProperty("redMuted", !error);
    m_summary->style()->unpolish(m_summary);
    m_summary->style()->polish(m_summary);
    // Error lines wrap and the summary comes and goes: let the dialog follow.
    layout()->activate();
    adjustSize();
}

bool componentsMissing(const red::services::EngineManager& engine)
{
    const red::services::EngineManager::Status& s = engine.status();
    return s.ytdlpPath.isEmpty() || s.jsRuntime.isEmpty() || s.ffmpegMissing;
}

void addUpdateComponentsAction(QMenu* menu, red::services::EngineManager& engine,
                               red::core::ThemeService& theme, QWidget* window)
{
#ifdef Q_OS_WIN
    auto* action = new QAction(UpdateComponentsDialog::tr("Update components…"), menu);
    menu->addAction(action);
    auto dialog = std::make_shared<QPointer<UpdateComponentsDialog>>(); // shared by the copies of the lambda
    const auto open = [&engine, &theme, window, dialog](bool setup) {
        if (dialog->isNull()) {
            auto* d = new UpdateComponentsDialog(engine, theme, window);
            d->setAttribute(Qt::WA_DeleteOnClose);
            *dialog = d;
        }
        if (setup) {
            (*dialog)->startSetup();
        }
        (*dialog)->show();
        (*dialog)->raise();
        (*dialog)->activateWindow();
    };
    QObject::connect(action, &QAction::triggered, window, [open] { open(false); });
    if (qEnvironmentVariable("REDW_DEBUG_OPEN") == u"update-components"_s) {
        QTimer::singleShot(2500, action, &QAction::trigger);
    } else if (!QStandardPaths::isTestModeEnabled()) {
        // First run of the minimal package: fetch the missing tools once the window is up.
        QTimer::singleShot(1500, window, [open, &engine] {
            if (componentsMissing(engine)) {
                open(true);
            }
        });
    }
#else
    Q_UNUSED(menu)
    Q_UNUSED(engine)
    Q_UNUSED(theme)
    Q_UNUSED(window)
#endif
}

} // namespace redw
