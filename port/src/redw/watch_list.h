// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the watch list (port/PORT.md). Videos picked from a feed to watch later, in
// place of a browser's "open in a new tab": Shift+click a video link, or right-click it and
// "Add to watch list". The list sits in the side rail (watch_list_panel.h), keeps its order
// (drag to change it), marks the videos already opened and never removes anything by itself.
// One list for every profile, saved as JSON next to the default profile's data.

#pragma once

#include <QAbstractListModel>
#include <QByteArray>
#include <QDate>
#include <QHash>
#include <QImage>
#include <QList>
#include <QSet>
#include <QString>
#include <QUrl>

#include <functional>

class QFileSystemWatcher;
class QMenu;
class QNetworkAccessManager;
class QWebEngineNewWindowRequest;
class QWebEngineView;
class QWidget;

namespace redw {

/// What the feed shows under a video, read from its watch page once, when it is added.
struct VideoDetails
{
    int seconds = -1;      ///< length; -1 unknown, 0 a live stream
    qint64 views = -1;     ///< as on the day it was added
    QString published;     ///< yyyy-MM-dd
    bool live = false;     ///< live now (no length)
};

/// Reads VideoDetails from a watch page's HTML (its embedded player response).
[[nodiscard]] VideoDetails watchPageDetails(const QByteArray& html);
/// "12:34", "1:02:03".
[[nodiscard]] QString formatDuration(int seconds);
/// "1.2M views", "532 views", as the feed writes them.
[[nodiscard]] QString formatViews(qint64 views);
/// "3 years ago", "2 days ago", from `date` to `now`.
[[nodiscard]] QString formatAge(const QDate& date, const QDate& now);

class WatchList : public QAbstractListModel
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(WatchList)

public:
    enum Role
    {
        UrlRole = Qt::UserRole + 1,
        VideoIdRole,
        ChannelRole,
        ThumbnailRole, ///< QImage, null until fetched
        OpenedRole,    ///< opened in the main view since it was added
        CurrentRole,   ///< what the main view shows now
        DurationRole,  ///< int seconds; -1 unknown, 0 live
        LiveRole,      ///< bool: a live stream
        PublishedRole, ///< QDate uploaded; invalid if unknown
        AddedRole,     ///< QDateTime put on the list
        ThumbnailPathRole, ///< QString: the saved picture, empty until fetched
    };

    /// `file`: the JSON file (created on the first change). `online`: look up titles and
    /// pictures (off in tests).
    explicit WatchList(const QString& file, bool online = true, QObject* parent = nullptr);
    ~WatchList() override = default;

    /// The application's list, created on first use.
    static WatchList& instance();
    /// Where the application's list lives: the default profile's data folder, whatever
    /// profile runs (--profile only renames the application, see application.cpp).
    [[nodiscard]] static QString defaultFile();

    /// The 11-character id when `url` is one video (watch, youtu.be, Shorts, live,
    /// YouTube Music), else empty.
    [[nodiscard]] static QString videoIdOf(const QUrl& url);
    /// `url` with only what replays it (v, list, index, t, start); youtu.be becomes
    /// www.youtube.com/watch. Empty when it is not one video.
    [[nodiscard]] static QUrl cleanUrl(const QUrl& url);

    [[nodiscard]] int rowCount(const QModelIndex& parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] Qt::ItemFlags flags(const QModelIndex& index) const override;
    [[nodiscard]] Qt::DropActions supportedDropActions() const override;

    /// Appends the video (a link already there only lights up). False: not one video.
    bool add(const QUrl& url, const QString& titleHint = {});
    [[nodiscard]] int indexOf(const QString& videoId) const;
    [[nodiscard]] bool contains(const QUrl& url) const { return indexOf(videoIdOf(url)) >= 0; }
    void removeAt(int row);
    /// Removes every entry already opened; returns how many.
    int removeOpened();
    /// Moves an entry so it ends at row `to`.
    bool move(int from, int to);
    /// The main view's URL: lights its entry and marks it opened.
    void setCurrentUrl(const QUrl& url);
    /// Asks the main view to open the entry.
    void open(int row);
    [[nodiscard]] QString file() const { return m_file; }

Q_SIGNALS:
    void openRequested(const QUrl& url);
    /// Show this row (just added, or added again).
    void highlightRequested(int row);

private:
    struct Entry
    {
        QString id;
        QUrl url;
        QString title;
        QString channel;
        qint64 added = 0; ///< ms since epoch
        bool opened = false;
        VideoDetails details;
        bool hasDetails = false; ///< read once; never refreshed
    };

    void load();
    void save();
    void reloadIfChanged();
    void fetchInfo(const QString& id);
    void fetchThumbnail(const QString& id);
    void fetchDetails(const QString& id);
    [[nodiscard]] QString thumbnailPath(const QString& id) const;
    void changed(int row);

    QString m_file;
    bool m_online;
    QList<Entry> m_entries;
    QString m_current;
    QByteArray m_saved; ///< what we last wrote or read, to tell another instance's write
    mutable QHash<QString, QImage> m_thumbnails;
    QSet<QString> m_fetching;
    QNetworkAccessManager* m_network = nullptr;
    QFileSystemWatcher* m_watcher = nullptr;
};

/// The web view's link menu: "Add to watch list" / "Remove from watch list" for a video link.
void addWatchListActions(QMenu* menu, const QUrl& link);
/// The page menu on a video page (no link under the mouse): "Copy video link" (the window's
/// own action, Ctrl+Shift+C) and "Add to watch list" / "Remove from watch list" for `page`.
/// Nothing for a page that is not a single video.
void addVideoPageActions(QMenu* menu, QWidget* view, const QUrl& page);
/// Shift+click on a video link (a user-initiated "new window"): added to the list instead.
/// True when it was taken.
bool takeIntoWatchList(QWebEngineNewWindowRequest& request);
/// Ties the list to the main view: its URL lights the entry, and an entry clicked opens
/// through `open` (the window's own openUrl, which switches to Music mode for Music links).
void attachWatchList(QWebEngineView* view, std::function<void(const QUrl&)> open);

} // namespace redw
