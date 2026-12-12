// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/open_link_bar.h"

#include "core/theme/theme_service.h"
#include "core/youtube_url.h"
#include "ui/red_style.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QHBoxLayout>
#include <QPushButton>
#include <QEvent>
#include <QFrame>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QRegularExpression>
#include <QUrl>
#include <QVBoxLayout>
#include <QWebEngineView>

using namespace Qt::StringLiterals;

namespace redw {

namespace {

constexpr int kMaxWidth = 640;
constexpr int kTop = 12;

class OpenLinkBar : public QFrame
{
public:
    OpenLinkBar(QWidget* view, red::core::ThemeService& theme, std::function<void(const QString&)> open)
        : QFrame(view)
        , m_view(view)
        , m_theme(theme)
        , m_open(std::move(open))
    {
        setObjectName(u"redwOpenLink"_s);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(10, 10, 10, 10);
        layout->setSpacing(6);
        m_edit = new QLineEdit(this);
        m_edit->setPlaceholderText(QApplication::translate("redw::OpenLink", "Paste or type a YouTube link"));
        m_edit->setClearButtonEnabled(true);
        m_edit->setMinimumHeight(34);
        m_edit->installEventFilter(this);
        m_paste = new QPushButton(QApplication::translate("redw::OpenLink", "Paste and open"), this);
        m_paste->setMinimumHeight(34);
        m_paste->setCursor(Qt::PointingHandCursor);
        m_paste->setFocusPolicy(Qt::NoFocus); // the field keeps focus, so a click does not close the bar
        auto* row = new QHBoxLayout;
        row->setSpacing(8);
        row->addWidget(m_edit, 1);
        row->addWidget(m_paste);
        layout->addLayout(row);
        connect(m_paste, &QPushButton::clicked, this, [this] {
            m_edit->setText(QApplication::clipboard()->text().trimmed());
            submit();
        });
        m_hint = new QLabel(this);
        m_hint->hide();
        layout->addWidget(m_hint);
        connect(m_edit, &QLineEdit::returnPressed, this, [this] { submit(); });
        connect(m_edit, &QLineEdit::textEdited, this, [this] { m_hint->hide(); adjustSize(); place(); });
        connect(&theme, &red::core::ThemeService::effectiveSchemeChanged, this, [this] { applyColors(); });
        view->installEventFilter(this);
        applyColors();
        hide();
    }

    void popUp()
    {
        // As in a browser: the page's address, selected, so Ctrl+V replaces it.
        const auto* web = qobject_cast<QWebEngineView*>(m_view);
        m_edit->setText(web != nullptr && !web->url().scheme().startsWith(u"data"_s) ? web->url().toString()
                                                                                       : QString());
        m_hint->hide();
        place();
        show();
        raise();
        m_edit->setFocus(Qt::ShortcutFocusReason);
        m_edit->selectAll();
    }

protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_view && event->type() == QEvent::Resize && isVisible()) {
            place();
        }
        if (watched == m_edit) {
            if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(event)->key() == Qt::Key_Escape) {
                close();
                return true;
            }
            if (event->type() == QEvent::FocusOut && !isAncestorOf(QApplication::focusWidget())) {
                // A click back on the page, or another window: gone, as a browser's popup.
                hide();
            }
        }
        return QFrame::eventFilter(watched, event);
    }

private:
    void place()
    {
        const int width = std::min(kMaxWidth, m_view->width() - 2 * kTop);
        setFixedWidth(std::max(width, 200));
        adjustSize();
        move((m_view->width() - this->width()) / 2, kTop);
    }

    void close()
    {
        hide();
        m_view->setFocus(Qt::OtherFocusReason);
    }

    void submit()
    {
        const QString url = youTubeUrlFromInput(m_edit->text());
        if (url.isEmpty()) {
            m_hint->setText(QApplication::translate("redw::OpenLink",
                                                    "Not a YouTube link. Paste a link from youtube.com or youtu.be."));
            m_hint->show();
            adjustSize();
            place();
            m_edit->selectAll();
            return;
        }
        close();
        m_open(url);
    }

    void applyColors()
    {
        const red::ui::Tokens t = red::ui::Tokens::forScheme(m_theme.isDark());
        setStyleSheet(u"QFrame#redwOpenLink { background: %1; border: 1px solid %2; border-radius: 12px; }"
                      u"QFrame#redwOpenLink QLineEdit { background: %3; color: %4; border: 1px solid %2;"
                      u" border-radius: 8px; padding: 2px 10px; font-size: 14px; }"
                      u"QFrame#redwOpenLink QLineEdit:focus { border-color: %5; }"
                      u"QFrame#redwOpenLink QLabel { color: %6; padding: 0 4px; }"
                      u"QFrame#redwOpenLink QPushButton { background: %7; color: %8; border: none;"
                      u" border-radius: 8px; padding: 0 14px; font-weight: 600; }"
                      u"QFrame#redwOpenLink QPushButton:hover { background: %9; }"_s
                          .arg(t.elevated.name(), t.border.name(), t.input.name(), t.text.name(), t.focusBorder.name(),
                               t.danger.name(), t.primary.name(), t.primaryText.name(), t.primaryHover.name()));
    }

    QWidget* m_view;
    red::core::ThemeService& m_theme;
    std::function<void(const QString&)> m_open;
    QLineEdit* m_edit = nullptr;
    QPushButton* m_paste = nullptr;
    QLabel* m_hint = nullptr;
};

} // namespace

QString youTubeUrlFromInput(const QString& text)
{
    const QString s = text.trimmed();
    if (s.isEmpty()) {
        return {};
    }
    static const QRegularExpression bareId(u"^[A-Za-z0-9_-]{11}$"_s);
    if (bareId.match(s).hasMatch()) {
        return u"https://www.youtube.com/watch?v="_s + s;
    }
    QUrl url = QUrl::fromUserInput(s);
    if (!url.isValid() || !red::core::isYouTubeHost(url.host())) {
        return {};
    }
    if (url.scheme() != u"https"_s && url.scheme() != u"http"_s) {
        return {};
    }
    url.setScheme(u"https"_s);
    return url.toString();
}

void addOpenLinkAction(QMenu* menu, QWidget* view, red::core::ThemeService& theme,
                       std::function<void(const QString&)> open)
{
    auto* bar = new OpenLinkBar(view, theme, std::move(open));
    auto* action = new QAction(QApplication::translate("redw::OpenLink", "Open link…"), menu);
    action->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_L));
    action->setShortcutContext(Qt::WindowShortcut);
    action->setToolTip(QApplication::translate("redw::OpenLink", "Open a YouTube link in the app"));
    QObject::connect(action, &QAction::triggered, bar, [bar] { bar->popUp(); });
    // On the window too: the shortcut works while the menu is closed.
    view->window()->addAction(action);
    menu->addAction(action);
}

} // namespace redw
