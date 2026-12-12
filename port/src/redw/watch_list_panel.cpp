// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/watch_list_panel.h"

#include "core/theme/theme_service.h"
#include "redw/watch_list.h"
#include "ui/red_style.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDrag>
#include <QDropEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QDateTime>
#include <QLabel>
#include <QLocale>
#include <QListView>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QStyledItemDelegate>
#include <QTextLayout>
#include <QTimer>
#include <QScreen>

#include <algorithm>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace redw {

namespace {

constexpr int kWideRow = 52;   // picture 64x36, two lines of title, the channel
constexpr int kNarrowRow = 44; // a 40x40 square cut from the picture's middle
constexpr int kWideThumbW = 64;
constexpr int kWideThumbH = 36;
constexpr int kMinRows = 3;
constexpr int kFlashMs = 1200;

/// Up to two lines of `text` in `width`, the second elided.
QStringList twoLines(const QString& text, const QFont& font, int width)
{
    QTextLayout layout(text, font);
    layout.beginLayout();
    QStringList out;
    QTextLine line = layout.createLine();
    if (line.isValid()) {
        line.setLineWidth(width);
        out << text.mid(line.textStart(), line.textLength()).trimmed();
        const QString rest = text.mid(line.textStart() + line.textLength()).trimmed();
        if (!rest.isEmpty()) {
            out << QFontMetrics(font).elidedText(rest, Qt::ElideRight, width);
        }
    }
    layout.endLayout();
    return out;
}

constexpr int kTipPictureWidth = 160;

class Delegate : public QStyledItemDelegate
{
public:
    Delegate(red::core::ThemeService& theme, QObject* parent)
        : QStyledItemDelegate(parent)
        , m_theme(theme)
    {}

    bool wide = true;
    int flashRow = -1;

    [[nodiscard]] QRect thumbRect(const QRect& r) const
    {
        if (wide) {
            return {r.x() + 4, r.y() + (r.height() - kWideThumbH) / 2, kWideThumbW, kWideThumbH};
        }
        const int side = std::min(r.width(), kNarrowRow - 4);
        return {r.x() + (r.width() - side) / 2, r.y() + (r.height() - side) / 2, side, side};
    }

    /// The remove button, shown under the mouse.
    [[nodiscard]] QRect closeRect(const QRect& r) const
    {
        if (wide) {
            return {r.right() - 19, r.y() + 3, 16, 16};
        }
        const QRect t = thumbRect(r);
        return {t.right() - 13, t.y() + 1, 14, 14};
    }

    [[nodiscard]] bool isDark() const { return m_theme.isDark(); }

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex&) const override
    {
        // Width 1: a top-to-bottom list stretches its rows to the viewport, whatever the rail's width.
        return {1, wide ? kWideRow : kNarrowRow};
    }

    void paint(QPainter* p, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const red::ui::Tokens t = red::ui::Tokens::forScheme(m_theme.isDark());
        const QRect r = option.rect;
        const bool hover = option.state.testFlag(QStyle::State_MouseOver);
        const bool current = index.data(WatchList::CurrentRole).toBool();
        const bool opened = index.data(WatchList::OpenedRole).toBool();
        p->save();
        p->setRenderHint(QPainter::Antialiasing);

        QColor background;
        if (index.row() == flashRow) {
            background = t.control;
            background.setAlpha(110);
        } else if (current || hover) {
            background = t.hover;
        }
        if (background.isValid()) {
            p->setPen(Qt::NoPen);
            p->setBrush(background);
            p->drawRoundedRect(wide ? r.adjusted(0, 1, 0, -1) : r.adjusted(-1, 1, 1, -1), 6, 6);
        }

        const QRect thumb = thumbRect(r);
        if (opened && !current) {
            p->setOpacity(0.45);
        }
        QPainterPath clip;
        clip.addRoundedRect(thumb, 4, 4);
        const QImage image = index.data(WatchList::ThumbnailRole).value<QImage>();
        if (image.isNull()) {
            p->fillPath(clip, t.elevated);
        } else {
            p->save();
            p->setClipPath(clip);
            const QSize fitted = image.size().scaled(thumb.size(), Qt::KeepAspectRatioByExpanding);
            const QRect target(thumb.center().x() - fitted.width() / 2 + 1, thumb.center().y() - fitted.height() / 2 + 1,
                               fitted.width(), fitted.height());
            p->drawImage(target, image);
            p->restore();
        }
        if (current) {
            p->setOpacity(1.0);
            p->setPen(QPen(t.brand, 2));
            p->setBrush(Qt::NoBrush);
            p->drawRoundedRect(QRectF(thumb).adjusted(1, 1, -1, -1), 4, 4);
        }

        if (wide) {
            const int left = thumb.right() + 8;
            const int width = r.right() - left - (hover ? 20 : 4);
            QFont titleFont = option.font;
            titleFont.setPointSizeF(titleFont.pointSizeF() - 1);
            QFont smallFont = option.font;
            smallFont.setPointSizeF(smallFont.pointSizeF() - 2);
            const QFontMetrics tm(titleFont);
            const QFontMetrics sm(smallFont);
            const QStringList lines = twoLines(index.data(Qt::DisplayRole).toString(), titleFont, width);
            const QString channel = index.data(WatchList::ChannelRole).toString();
            const int total = static_cast<int>(lines.size()) * tm.height() + (channel.isEmpty() ? 0 : sm.height());
            int y = r.y() + (r.height() - total) / 2;
            p->setFont(titleFont);
            p->setPen(opened && !current ? t.muted : t.text);
            for (const QString& line : lines) {
                p->drawText(QRect(left, y, width, tm.height()), Qt::AlignLeft | Qt::AlignVCenter, line);
                y += tm.height();
            }
            if (!channel.isEmpty()) {
                p->setFont(smallFont);
                p->setPen(t.muted);
                p->drawText(QRect(left, y, width, sm.height()), Qt::AlignLeft | Qt::AlignVCenter,
                            sm.elidedText(channel, Qt::ElideRight, width));
            }
        }
        p->setOpacity(1.0);

        if (opened) {
            // A small tick on the picture's corner: already opened.
            const int d = wide ? 14 : 10;
            const QRectF badge(thumb.left() + 2, thumb.bottom() - d - 1, d, d);
            p->setPen(Qt::NoPen);
            p->setBrush(t.success);
            p->drawEllipse(badge);
            QPen tick(Qt::white, wide ? 1.8 : 1.4);
            tick.setCapStyle(Qt::RoundCap);
            p->setPen(tick);
            const QPointF c = badge.center();
            const qreal s = d / 4.0;
            p->drawPolyline(QList<QPointF>{c + QPointF(-s, 0), c + QPointF(-s / 3, s * 0.8), c + QPointF(s * 1.1, -s * 0.8)});
        }

        if (hover) {
            const QRectF x = closeRect(r);
            p->setPen(Qt::NoPen);
            p->setBrush(wide ? t.elevated : QColor(0, 0, 0, 170));
            p->drawEllipse(x);
            QPen pen(wide ? t.text : QColor(Qt::white), wide ? 1.5 : 1.3);
            pen.setCapStyle(Qt::RoundCap);
            p->setPen(pen);
            const qreal s = x.width() / 4.5;
            const QPointF c = x.center();
            p->drawLine(c + QPointF(-s, -s), c + QPointF(s, s));
            p->drawLine(c + QPointF(-s, s), c + QPointF(s, -s));
        }
        p->restore();
    }

private:
    red::core::ThemeService& m_theme;
};

class View : public QListView
{
public:
    View(WatchList& list, Delegate* delegate, QWidget* parent)
        : QListView(parent)
        , m_list(list)
        , m_delegate(delegate)
    {
        setModel(&list);
        setItemDelegate(delegate);
        setFrameShape(QFrame::NoFrame);
        setUniformItemSizes(true);
        setVerticalScrollMode(ScrollPerPixel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSelectionMode(SingleSelection);
        setEditTriggers(NoEditTriggers);
        setMouseTracking(true);
        viewport()->setAttribute(Qt::WA_Hover);
        viewport()->setAutoFillBackground(false);
        setAutoFillBackground(false);
        setStyleSheet(u"QListView { background: transparent; }"_s);
        // Like the rail's buttons: Tab reaches it, a click leaves focus on the page.
        setFocusPolicy(Qt::TabFocus);
        setDragEnabled(true);
        setAcceptDrops(true);
        setDropIndicatorShown(true);
        setDragDropMode(DragDrop);
        setDefaultDropAction(Qt::MoveAction);
        setCursor(Qt::PointingHandCursor);
    }

protected:
    bool viewportEvent(QEvent* event) override
    {
        // Our own tip, not QToolTip (which places itself under the cursor): beside the list and
        // level with the row's middle, so the list stays visible.
        switch (event->type()) {
        case QEvent::ToolTip: {
            const QModelIndex index = indexAt(static_cast<QHelpEvent*>(event)->pos());
            if (index.isValid() && m_dragRow < 0) {
                showTip(index);
            } else {
                hideTip();
            }
            return true;
        }
        case QEvent::MouseMove:
            if (m_tipRow >= 0 && indexAt(static_cast<QMouseEvent*>(event)->position().toPoint()).row() != m_tipRow) {
                hideTip();
            }
            break;
        case QEvent::Leave:
        case QEvent::MouseButtonPress:
        case QEvent::Wheel:
        case QEvent::Hide:
            hideTip();
            break;
        default:
            break;
        }
        return QListView::viewportEvent(event);
    }

    void scrollContentsBy(int dx, int dy) override
    {
        hideTip();
        QListView::scrollContentsBy(dx, dy);
    }

    void showTip(const QModelIndex& index)
    {
        const QString text = tipHtml(index);
        if (m_tip == nullptr) {
            m_tip = new QLabel(this, Qt::ToolTip | Qt::FramelessWindowHint);
            m_tip->setObjectName(u"redwWatchTip"_s);
            m_tip->setTextFormat(Qt::RichText);
            m_tip->setAttribute(Qt::WA_ShowWithoutActivating);
            m_tip->setAttribute(Qt::WA_TransparentForMouseEvents);
        }
        const red::ui::Tokens t = red::ui::Tokens::forScheme(m_delegate->isDark());
        m_tip->setStyleSheet(u"QLabel#redwWatchTip { background: %1; color: %2; border: 1px solid %3;"
                             u" padding: 6px 8px; }"_s.arg(t.elevated.name(), t.text.name(), t.border.name()));
        m_tip->setText(text);
        m_tip->adjustSize();
        const QRect row = visualRect(index);
        const int left = mapToGlobal(QPoint(width() + 10, 0)).x();
        const int centre = viewport()->mapToGlobal(row.center()).y();
        const QRect area = screen()->availableGeometry();
        const int top = std::clamp(centre - m_tip->height() / 2, area.top(),
                                   std::max(area.top(), area.bottom() - m_tip->height()));
        m_tip->move(left, top);
        m_tip->show();
        m_tipRow = index.row();
    }

    /// The hover card: the whole picture, then the title, channel, length and age, as the feed
    /// shows them, in the theme's colours.
    [[nodiscard]] QString tipHtml(const QModelIndex& index) const
    {
        const red::ui::Tokens t = red::ui::Tokens::forScheme(m_delegate->isDark());
        const auto esc = [](const QString& s) { return s.toHtmlEscaped(); };
        QString info = u"<div style=\"font-size:15px; font-weight:600; color:%1;\">%2</div>"_s.arg(
            t.text.name(), esc(index.data().toString()));
        if (const QString channel = index.data(WatchList::ChannelRole).toString(); !channel.isEmpty()) {
            info += u"<div style=\"font-size:13px; color:%1; margin-top:2px;\">%2</div>"_s.arg(t.muted.name(),
                                                                                              esc(channel));
        }
        // The length as the feed's badge on a picture; LIVE in red.
        QStringList facts;
        const int seconds = index.data(WatchList::DurationRole).toInt();
        if (index.data(WatchList::LiveRole).toBool()) {
            facts << u"<span style=\"background:%1; color:%2; font-weight:600;\">&nbsp;%3&nbsp;</span>"_s.arg(
                t.brand.name(), t.brandText.name(), esc(WatchList::tr("LIVE")));
        } else if (seconds > 0) {
            facts << u"<span style=\"background:%1; color:%2; font-weight:600;\">&nbsp;%3&nbsp;</span>"_s.arg(
                t.bg.name(), t.text.name(), esc(formatDuration(seconds)));
        }
        if (const QDate published = index.data(WatchList::PublishedRole).toDate(); published.isValid()) {
            facts << u"<span style=\"color:%1;\">%2</span>"_s.arg(
                t.text.name(), esc(formatAge(published, QDate::currentDate())));
        }
        if (!facts.isEmpty()) {
            info += u"<div style=\"font-size:13px; margin-top:8px;\">%1</div>"_s.arg(facts.join(u"&nbsp;&nbsp;"_s));
        }
        QStringList status;
        if (index.data(WatchList::CurrentRole).toBool()) {
            status << u"<span style=\"color:%1; font-weight:600;\">%2</span>"_s.arg(
                t.brand.name(), esc(WatchList::tr("▶ Playing now")));
        } else if (index.data(WatchList::OpenedRole).toBool()) {
            status << u"<span style=\"color:%1; font-weight:600;\">%2</span>"_s.arg(
                t.success.name(), esc(WatchList::tr("✓ Opened")));
        }
        if (const QDateTime added = index.data(WatchList::AddedRole).toDateTime(); added.isValid()) {
            status << u"<span style=\"color:%1;\">%2</span>"_s.arg(
                t.muted.name(), esc(WatchList::tr("Added %1").arg(QLocale().toString(added.date(), u"MMM d, yyyy"_s))));
        }
        if (!status.isEmpty()) {
            info += u"<div style=\"font-size:12px; margin-top:8px;\">%1</div>"_s.arg(status.join(u" &nbsp;·&nbsp; "_s));
        }
        const QString picture = index.data(WatchList::ThumbnailPathRole).toString();
        if (picture.isEmpty()) {
            return info;
        }
        return u"<table cellspacing=\"0\" cellpadding=\"0\"><tr>"
               u"<td valign=\"middle\"><img src=\"%1\" width=\"%2\" height=\"%3\"></td>"
               u"<td width=\"14\"></td>"
               u"<td valign=\"middle\" width=\"240\">%4</td></tr></table>"_s
            .arg(QUrl::fromLocalFile(picture).toString())
            .arg(kTipPictureWidth)
            .arg(kTipPictureWidth * 9 / 16)
            .arg(info);
    }

    void hideTip()
    {
        if (m_tip != nullptr) {
            m_tip->hide();
        }
        m_tipRow = -1;
    }

    void mousePressEvent(QMouseEvent* event) override
    {
        m_pressRow = -1;
        const QModelIndex index = indexAt(event->position().toPoint());
        if (index.isValid() && event->button() == Qt::LeftButton &&
            m_delegate->closeRect(visualRect(index)).contains(event->position().toPoint())) {
            m_list.removeAt(index.row());
            m_swallowRelease = true;
            return;
        }
        if (index.isValid() && event->button() == Qt::LeftButton) {
            m_pressRow = index.row();
        }
        QListView::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (m_swallowRelease) {
            m_swallowRelease = false;
            return;
        }
        const QModelIndex index = indexAt(event->position().toPoint());
        const int pressed = m_pressRow;
        m_pressRow = -1;
        QListView::mouseReleaseEvent(event);
        if (event->button() == Qt::LeftButton && index.isValid() && index.row() == pressed) {
            m_list.open(index.row());
        }
    }

    void startDrag(Qt::DropActions supportedActions) override
    {
        m_pressRow = -1; // a drag is not a click
        m_dragRow = currentIndex().row();
        QListView::startDrag(supportedActions);
        m_dragRow = -1;
    }

    void dragEnterEvent(QDragEnterEvent* event) override
    {
        if (event->source() != this) {
            event->ignore();
            return;
        }
        QListView::dragEnterEvent(event);
    }

    void dropEvent(QDropEvent* event) override
    {
        if (event->source() != this || m_dragRow < 0) {
            event->ignore();
            return;
        }
        const QPoint pos = event->position().toPoint();
        const QModelIndex index = indexAt(pos);
        int to = m_list.rowCount() - 1;
        if (index.isValid()) {
            const QRect rect = visualRect(index);
            to = pos.y() < rect.center().y() ? index.row() : index.row() + 1;
            if (to > m_dragRow) {
                --to;
            }
        }
        m_list.move(m_dragRow, to);
        // Not a move for the view: it would delete the dragged row itself.
        event->setDropAction(Qt::CopyAction);
        event->accept();
        stopAutoScroll();
        setState(NoState);
        viewport()->update();
    }

    void contextMenuEvent(QContextMenuEvent* event) override
    {
        const QModelIndex index = indexAt(event->pos());
        auto* menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        if (index.isValid()) {
            const int row = index.row();
            const QUrl url = index.data(WatchList::UrlRole).toUrl();
            QAction* open = menu->addAction(WatchList::tr("Open"));
            connect(open, &QAction::triggered, this, [this, row] { m_list.open(row); });
            QAction* copy = menu->addAction(WatchList::tr("Copy link"));
            connect(copy, &QAction::triggered, this, [url] { QApplication::clipboard()->setText(url.toString()); });
            menu->addSeparator();
            QAction* remove = menu->addAction(WatchList::tr("Remove"));
            connect(remove, &QAction::triggered, this, [this, row] { m_list.removeAt(row); });
        }
        bool anyOpened = false;
        for (int r = 0; r < m_list.rowCount(); ++r) {
            anyOpened = anyOpened || m_list.index(r).data(WatchList::OpenedRole).toBool();
        }
        if (anyOpened) {
            QAction* clear = menu->addAction(WatchList::tr("Remove opened videos"));
            connect(clear, &QAction::triggered, this, [this] { m_list.removeOpened(); });
        }
        if (menu->isEmpty()) {
            delete menu;
            return;
        }
        menu->popup(event->globalPos());
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        const int row = currentIndex().row();
        if ((event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) && row >= 0) {
            m_list.removeAt(row);
            return;
        }
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && row >= 0) {
            m_list.open(row);
            return;
        }
        QListView::keyPressEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        QListView::paintEvent(event);
        if (m_list.rowCount() > 0 || !m_delegate->wide) {
            return;
        }
        QPainter p(viewport());
        QFont font = this->font();
        font.setPointSizeF(font.pointSizeF() - 1.5);
        p.setFont(font);
        p.setPen(palette().color(QPalette::PlaceholderText));
        p.drawText(viewport()->rect().adjusted(8, 4, -8, -4), Qt::AlignTop | Qt::AlignLeft | Qt::TextWordWrap,
                   WatchList::tr("Shift+click a video, or right-click it and choose \"Add to watch list\", to keep "
                                 "it here for later."));
    }

private:
    WatchList& m_list;
    Delegate* m_delegate;
    int m_pressRow = -1;
    int m_dragRow = -1;
    QLabel* m_tip = nullptr;
    int m_tipRow = -1;
    bool m_swallowRelease = false;
};

class Panel : public QWidget
{
public:
    Panel(red::core::ThemeService& theme, QWidget* parent)
        : QWidget(parent)
        , m_theme(theme)
        , m_list(WatchList::instance())
    {
        setObjectName(u"redwWatchList"_s);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 4, 0, 4);
        layout->setSpacing(4);
        m_line = new QFrame(this);
        m_line->setProperty("redSeparator", true);
        layout->addWidget(m_line, 0, Qt::AlignHCenter);
        auto* header = new QHBoxLayout;
        header->setContentsMargins(8, 2, 8, 0);
        m_title = new QLabel(WatchList::tr("Watch list"), this);
        m_count = new QLabel(this);
        header->addWidget(m_title);
        header->addStretch(1);
        header->addWidget(m_count);
        layout->addLayout(header);
        m_delegate = new Delegate(theme, this);
        m_view = new View(m_list, m_delegate, this);
        // Never wider than the rail: the narrow rail is 40 px inside, and a minimum width
        // here would widen the rail's scrolled content and push its buttons out of sight.
        m_view->setMinimumWidth(1);
        m_title->setMinimumWidth(1);
        layout->addWidget(m_view, 1);
        m_flash = new QTimer(this);
        m_flash->setSingleShot(true);
        connect(m_flash, &QTimer::timeout, this, [this] {
            m_delegate->flashRow = -1;
            m_view->viewport()->update();
        });
        connect(&m_list, &WatchList::highlightRequested, this, [this](int row) {
            m_view->scrollTo(m_list.index(row));
            m_delegate->flashRow = row;
            m_view->viewport()->update();
            m_flash->start(kFlashMs);
        });
        for (auto signal : {&QAbstractItemModel::rowsInserted, &QAbstractItemModel::rowsRemoved}) {
            connect(&m_list, signal, this, [this] { updateCount(); });
        }
        connect(&m_list, &QAbstractItemModel::modelReset, this, [this] { updateCount(); });
        connect(&theme, &red::core::ThemeService::effectiveSchemeChanged, this, [this] { applyColors(); });
        applyMode(false);
        applyColors();
        updateCount();
    }

protected:
    /// The mode follows the rail (52 or 200 px wide), not this panel's own width.
    void showEvent(QShowEvent* event) override
    {
        QWidget::showEvent(event);
        if (m_rail == nullptr) {
            for (QWidget* w = parentWidget(); w != nullptr; w = w->parentWidget()) {
                if (w->property("redRail").toBool()) {
                    m_rail = w;
                    w->installEventFilter(this);
                    break;
                }
            }
        }
        applyMode(m_rail != nullptr ? m_rail->width() > 100 : width() > 100);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_rail && event->type() == QEvent::Resize) {
            applyMode(m_rail->width() > 100);
        }
        return QWidget::eventFilter(watched, event);
    }

private:
    void applyMode(bool wide)
    {
        if (wide == m_wide) {
            return;
        }
        m_wide = wide;
        m_delegate->wide = wide;
        m_title->setVisible(wide);
        m_count->setVisible(wide);
        // Icons only, the rail is 40 px inside: no room for a scroll bar (the wheel scrolls).
        m_view->setVerticalScrollBarPolicy(wide ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
        m_line->setFixedWidth(wide ? 176 : 24);
        m_view->setMinimumHeight(kMinRows * (wide ? kWideRow : kNarrowRow) + 2);
        m_view->doItemsLayout();
        m_view->viewport()->update();
    }

    void applyColors()
    {
        const red::ui::Tokens t = red::ui::Tokens::forScheme(m_theme.isDark());
        m_title->setStyleSheet(u"color:%1;font-size:11px;font-weight:600;"_s.arg(t.muted.name()));
        m_count->setStyleSheet(u"color:%1;font-size:11px;"_s.arg(t.muted.name()));
        m_view->viewport()->update();
    }

    void updateCount()
    {
        const int n = m_list.rowCount();
        m_count->setText(n > 0 ? QString::number(n) : QString());
    }

    red::core::ThemeService& m_theme;
    WatchList& m_list;
    QFrame* m_line = nullptr;
    QLabel* m_title = nullptr;
    QLabel* m_count = nullptr;
    Delegate* m_delegate = nullptr;
    View* m_view = nullptr;
    QTimer* m_flash = nullptr;
    QWidget* m_rail = nullptr;
    bool m_wide = true; // the constructor's applyMode(false) then runs in full
};

} // namespace

QWidget* createWatchListPanel(red::core::ThemeService& theme, QWidget* parent)
{
    return new Panel(theme, parent);
}

} // namespace redw
