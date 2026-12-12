// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/watch_list.h"

#include "core/youtube_url.h"

#include <QAction>
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QLocale>
#include <QLoggingCategory>
#include <QMenu>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTimer>
#include <QUrlQuery>
#include <QWebEngineNewWindowRequest>
#include <QWebEngineView>
#include <QWidget>

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace redw {

namespace {
Q_LOGGING_CATEGORY(lcWatchList, "redw.watchlist")

constexpr int kTimeoutMs = 15000;
constexpr int kThumbWidth = 320;   // kept sharp for high-DPI screens
constexpr int kTooltipWidth = 160; // the whole picture in the hover tooltip

QString firstMatch(const QByteArray& html, qsizetype from, const QRegularExpression& re)
{
    const QRegularExpressionMatch m = re.match(QString::fromUtf8(html.mid(from, 400000)));
    return m.hasMatch() ? m.captured(1) : QString();
}
} // namespace

VideoDetails watchPageDetails(const QByteArray& html)
{
    VideoDetails d;
    // The player response's "videoDetails" carries length, views and live; its microformat
    // the publish date.
    const qsizetype details = html.indexOf("\"videoDetails\":{");
    if (details >= 0) {
        static const QRegularExpression length(u"\"lengthSeconds\":\"(\\d+)\""_s);
        static const QRegularExpression views(u"\"viewCount\":\"(\\d+)\""_s);
        static const QRegularExpression live(u"\"isLive\":(true)"_s);
        bool ok = false;
        if (const int s = firstMatch(html, details, length).toInt(&ok); ok) {
            d.seconds = s;
        }
        if (const qint64 v = firstMatch(html, details, views).toLongLong(&ok); ok) {
            d.views = v;
        }
        const QString section = QString::fromUtf8(html.mid(details, 20000));
        d.live = live.match(section).hasMatch();
    }
    static const QRegularExpression publish(u"\"(?:publishDate|uploadDate)\":\"(\\d{4}-\\d{2}-\\d{2})"_s);
    d.published = firstMatch(html, std::max<qsizetype>(0, html.indexOf("\"microformat\"")), publish);
    if (d.published.isEmpty()) {
        d.published = firstMatch(html, 0, publish);
    }
    return d;
}

QString formatDuration(int seconds)
{
    const int h = seconds / 3600;
    const int m = (seconds / 60) % 60;
    const int s = seconds % 60;
    return h > 0 ? u"%1:%2:%3"_s.arg(h).arg(m, 2, 10, u'0').arg(s, 2, 10, u'0')
                 : u"%1:%2"_s.arg(m).arg(s, 2, 10, u'0');
}

QString formatViews(qint64 views)
{
    const auto shortNumber = [](double value, const char* suffix) {
        // 1.2M, 12M, 120M: one decimal below 10, as the feed does.
        const QString n = value < 10 ? QString::number(std::floor(value * 10) / 10, 'f', 1) : QString::number(std::floor(value));
        return (n.endsWith(u".0"_s) ? n.chopped(2) : n) + QLatin1StringView(suffix);
    };
    QString n;
    if (views >= 1'000'000'000) {
        n = shortNumber(static_cast<double>(views) / 1e9, "B");
    } else if (views >= 1'000'000) {
        n = shortNumber(static_cast<double>(views) / 1e6, "M");
    } else if (views >= 1'000) {
        n = shortNumber(static_cast<double>(views) / 1e3, "K");
    } else {
        n = QString::number(views);
    }
    return views == 1 ? WatchList::tr("1 view") : WatchList::tr("%1 views").arg(n);
}

QString formatAge(const QDate& date, const QDate& now)
{
    const qint64 days = date.daysTo(now);
    // Spelled out per unit: no translation file to pick the plural forms.
    const auto ago = [](int n, const char* one, const char* many) {
        return n == 1 ? WatchList::tr(one) : WatchList::tr(many).arg(n);
    };
    if (days < 1) {
        return WatchList::tr("today");
    }
    if (days < 7) {
        return ago(static_cast<int>(days), "1 day ago", "%1 days ago");
    }
    if (days < 31) {
        return ago(static_cast<int>(days / 7), "1 week ago", "%1 weeks ago");
    }
    int months = (now.year() - date.year()) * 12 + now.month() - date.month();
    if (now.day() < date.day()) {
        --months;
    }
    if (months < 12) {
        return ago(std::max(1, months), "1 month ago", "%1 months ago");
    }
    return ago(months / 12, "1 year ago", "%1 years ago");
}

WatchList::WatchList(const QString& file, bool online, QObject* parent)
    : QAbstractListModel(parent)
    , m_file(file)
    , m_online(online)
{
    if (m_online) {
        m_network = new QNetworkAccessManager(this);
    }
    load();
    // Another instance (another profile) writes the same file: follow it.
    m_watcher = new QFileSystemWatcher(this);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    m_watcher->addPath(QFileInfo(m_file).absolutePath());
    if (QFileInfo::exists(m_file)) {
        m_watcher->addPath(m_file);
    }
    const auto follow = [this] {
        // A save replaces the file: watch the new one, after the writer is done.
        QTimer::singleShot(200, this, [this] {
            if (QFileInfo::exists(m_file) && !m_watcher->files().contains(m_file)) {
                m_watcher->addPath(m_file);
            }
            reloadIfChanged();
        });
    };
    connect(m_watcher, &QFileSystemWatcher::fileChanged, this, follow);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, follow);
}

WatchList& WatchList::instance()
{
    static WatchList* list = new WatchList(defaultFile(), true, QCoreApplication::instance());
    return *list;
}

QString WatchList::defaultFile()
{
    QString dir = writableLocation(QStandardPaths::AppDataLocation);
    // --profile <name> runs as "<app>-<name>" with its own folder; the list is shared, so it
    // lives in the plain "<app>" folder next to it. Portable mode has one data folder anyway.
    const QString app = QCoreApplication::applicationName();
    const qsizetype dash = app.indexOf(u'-');
    if (!isPortable() && dash > 0 && dir.endsWith(app)) {
        dir = dir.left(dir.size() - app.size()) + app.left(dash);
    }
    return dir + u"/watchlist.json"_s;
}

QString WatchList::videoIdOf(const QUrl& url)
{
    const red::core::YouTubeUrlInfo info = red::core::classifyYouTubeUrl(url);
    return info.kind == red::core::YouTubeUrlKind::Video && !info.isTv ? info.videoId : QString();
}

QUrl WatchList::cleanUrl(const QUrl& url)
{
    const QString id = videoIdOf(url);
    if (id.isEmpty()) {
        return {};
    }
    const QUrlQuery in(url);
    QUrlQuery keep;
    QUrl out;
    out.setScheme(u"https"_s);
    if (url.host().compare(u"youtu.be"_s, Qt::CaseInsensitive) == 0 ||
        url.host().endsWith(u".youtu.be"_s, Qt::CaseInsensitive)) {
        out.setHost(u"www.youtube.com"_s);
        out.setPath(u"/watch"_s);
        keep.addQueryItem(u"v"_s, id);
    } else {
        out.setHost(url.host());
        out.setPath(url.path());
    }
    for (const QString& key : {u"v"_s, u"list"_s, u"index"_s, u"t"_s, u"start"_s}) {
        if (in.hasQueryItem(key) && !keep.hasQueryItem(key)) {
            keep.addQueryItem(key, in.queryItemValue(key, QUrl::FullyDecoded));
        }
    }
    out.setQuery(keep);
    return out;
}

int WatchList::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : static_cast<int>(m_entries.size());
}

QVariant WatchList::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size()) {
        return {};
    }
    const Entry& e = m_entries.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
        return e.title.isEmpty() ? tr("YouTube video %1").arg(e.id) : e.title;
    case Qt::ToolTipRole: {
        // The whole picture, bigger than the rail's, with the title and channel to its right.
        QString text = u"<b>%1</b>"_s.arg((e.title.isEmpty() ? e.url.toString() : e.title).toHtmlEscaped());
        if (!e.channel.isEmpty()) {
            text += u"<br>"_s + e.channel.toHtmlEscaped();
        }
        if (e.hasDetails) {
            QStringList facts;
            const VideoDetails& d = e.details;
            if (d.live) {
                facts << tr("Live");
            } else if (d.seconds > 0) {
                facts << formatDuration(d.seconds);
            }
            if (const QDate date = QDate::fromString(d.published, Qt::ISODate); date.isValid()) {
                facts << formatAge(date, QDate::currentDate());
            }
            if (!facts.isEmpty()) {
                text += u"<br>"_s + facts.join(u" · "_s).toHtmlEscaped();
            }
        }
        if (e.added > 0) {
            text += u"<br>"_s + tr("Added %1")
                                    .arg(QLocale().toString(QDateTime::fromMSecsSinceEpoch(e.added).date(),
                                                            QLocale::ShortFormat))
                                    .toHtmlEscaped();
        }
        if (e.opened) {
            text += u"<br><i>%1</i>"_s.arg(tr("Opened").toHtmlEscaped());
        }
        if (!QFileInfo::exists(thumbnailPath(e.id))) {
            return text;
        }
        return u"<table cellspacing=\"0\" cellpadding=\"0\"><tr>"
               u"<td><img src=\"%1\" width=\"%2\" height=\"%3\"></td>"
               u"<td width=\"12\"></td>"
               u"<td valign=\"top\" width=\"220\">%4</td></tr></table>"_s
            .arg(QUrl::fromLocalFile(thumbnailPath(e.id)).toString())
            .arg(kTooltipWidth)
            .arg(kTooltipWidth * 9 / 16)
            .arg(text);
    }
    case UrlRole:
        return e.url;
    case VideoIdRole:
        return e.id;
    case ChannelRole:
        return e.channel;
    case ThumbnailRole: {
        auto it = m_thumbnails.find(e.id);
        if (it == m_thumbnails.end()) {
            QImage image(thumbnailPath(e.id));
            it = m_thumbnails.insert(e.id, image);
        }
        return it.value();
    }
    case OpenedRole:
        return e.opened;
    case CurrentRole:
        return !m_current.isEmpty() && e.id == m_current;
    case DurationRole:
        return e.hasDetails ? e.details.seconds : -1;
    case LiveRole:
        return e.hasDetails && e.details.live;
    case PublishedRole:
        return e.hasDetails ? QDate::fromString(e.details.published, Qt::ISODate) : QDate();
    case AddedRole:
        return e.added > 0 ? QDateTime::fromMSecsSinceEpoch(e.added) : QDateTime();
    case ThumbnailPathRole:
        return QFileInfo::exists(thumbnailPath(e.id)) ? thumbnailPath(e.id) : QString();
    default:
        return {};
    }
}

Qt::ItemFlags WatchList::flags(const QModelIndex& index) const
{
    if (!index.isValid()) {
        return Qt::ItemIsDropEnabled;
    }
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled;
}

Qt::DropActions WatchList::supportedDropActions() const
{
    return Qt::CopyAction | Qt::MoveAction;
}

bool WatchList::add(const QUrl& url, const QString& titleHint)
{
    const QUrl clean = cleanUrl(url);
    if (clean.isEmpty()) {
        return false;
    }
    const QString id = videoIdOf(clean);
    if (const int row = indexOf(id); row >= 0) {
        Q_EMIT highlightRequested(row);
        return true;
    }
    const int row = static_cast<int>(m_entries.size());
    beginInsertRows({}, row, row);
    Entry e;
    e.id = id;
    e.url = clean;
    e.title = titleHint.simplified();
    e.added = QDateTime::currentMSecsSinceEpoch();
    m_entries << e;
    endInsertRows();
    qCInfo(lcWatchList) << "added" << id;
    save();
    fetchInfo(id);
    fetchThumbnail(id);
    fetchDetails(id);
    Q_EMIT highlightRequested(row);
    return true;
}

int WatchList::indexOf(const QString& videoId) const
{
    if (videoId.isEmpty()) {
        return -1;
    }
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).id == videoId) {
            return i;
        }
    }
    return -1;
}

void WatchList::removeAt(int row)
{
    if (row < 0 || row >= m_entries.size()) {
        return;
    }
    const QString id = m_entries.at(row).id;
    beginRemoveRows({}, row, row);
    m_entries.removeAt(row);
    endRemoveRows();
    QFile::remove(thumbnailPath(id));
    m_thumbnails.remove(id);
    qCInfo(lcWatchList) << "removed" << id;
    save();
}

int WatchList::removeOpened()
{
    int removed = 0;
    for (int row = static_cast<int>(m_entries.size()) - 1; row >= 0; --row) {
        if (m_entries.at(row).opened) {
            const QString id = m_entries.at(row).id;
            beginRemoveRows({}, row, row);
            m_entries.removeAt(row);
            endRemoveRows();
            QFile::remove(thumbnailPath(id));
            m_thumbnails.remove(id);
            ++removed;
        }
    }
    if (removed > 0) {
        save();
    }
    return removed;
}

bool WatchList::move(int from, int to)
{
    const int n = static_cast<int>(m_entries.size());
    if (from < 0 || from >= n || to < 0 || to >= n || from == to) {
        return false;
    }
    // beginMoveRows wants the row the entry goes in front of, counted before the move.
    if (!beginMoveRows({}, from, from, {}, to > from ? to + 1 : to)) {
        return false;
    }
    m_entries.move(from, to);
    endMoveRows();
    save();
    return true;
}

void WatchList::setCurrentUrl(const QUrl& url)
{
    const QString id = videoIdOf(url);
    if (id == m_current) {
        return;
    }
    const int before = indexOf(m_current);
    m_current = id;
    changed(before);
    const int now = indexOf(id);
    if (now >= 0 && !m_entries.at(now).opened) {
        m_entries[now].opened = true;
        save();
    }
    changed(now);
}

void WatchList::open(int row)
{
    if (row >= 0 && row < m_entries.size()) {
        Q_EMIT openRequested(m_entries.at(row).url);
    }
}

void WatchList::changed(int row)
{
    if (row >= 0 && row < m_entries.size()) {
        Q_EMIT dataChanged(index(row), index(row));
    }
}

QString WatchList::thumbnailPath(const QString& id) const
{
    return QFileInfo(m_file).absolutePath() + u"/watchlist-pictures/"_s + id + u".jpg"_s;
}

void WatchList::load()
{
    QFile f(m_file);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    m_saved = f.readAll();
    const QJsonArray items = QJsonDocument::fromJson(m_saved).object().value(u"videos"_s).toArray();
    QList<Entry> entries;
    QSet<QString> seen;
    for (const QJsonValue& v : items) {
        const QJsonObject o = v.toObject();
        Entry e;
        e.url = cleanUrl(QUrl(o.value(u"url"_s).toString()));
        e.id = videoIdOf(e.url);
        if (e.id.isEmpty() || seen.contains(e.id)) {
            continue;
        }
        seen.insert(e.id);
        e.title = o.value(u"title"_s).toString();
        e.channel = o.value(u"channel"_s).toString();
        e.added = static_cast<qint64>(o.value(u"added"_s).toDouble());
        e.opened = o.value(u"opened"_s).toBool();
        if (const QJsonObject d = o.value(u"details"_s).toObject(); !d.isEmpty()) {
            e.hasDetails = true;
            e.details.seconds = d.value(u"seconds"_s).toInt(-1);
            e.details.views = static_cast<qint64>(d.value(u"views"_s).toDouble(-1));
            e.details.published = d.value(u"published"_s).toString();
            e.details.live = d.value(u"live"_s).toBool();
        }
        entries << e;
    }
    m_entries = entries;
    for (const Entry& e : std::as_const(m_entries)) {
        if (e.title.isEmpty() || e.channel.isEmpty()) {
            fetchInfo(e.id);
        }
        if (!e.hasDetails) {
            fetchDetails(e.id); // added by an earlier version: once, then kept as it is
        }
        // Missing, or kept small by an earlier version: fetch the whole picture.
        if (QImageReader(thumbnailPath(e.id)).size().width() < kThumbWidth) {
            fetchThumbnail(e.id);
        }
    }
}

void WatchList::reloadIfChanged()
{
    QFile f(m_file);
    if (!f.open(QIODevice::ReadOnly)) {
        return;
    }
    if (f.readAll() == m_saved) {
        return; // our own write
    }
    qCInfo(lcWatchList) << "reloading: changed by another window";
    beginResetModel();
    m_thumbnails.clear();
    load();
    endResetModel();
}

void WatchList::save()
{
    QJsonArray items;
    for (const Entry& e : std::as_const(m_entries)) {
        QJsonObject o;
        o[u"url"_s] = e.url.toString();
        o[u"title"_s] = e.title;
        o[u"channel"_s] = e.channel;
        o[u"added"_s] = static_cast<double>(e.added);
        o[u"opened"_s] = e.opened;
        if (e.hasDetails) {
            QJsonObject d;
            d[u"seconds"_s] = e.details.seconds;
            d[u"views"_s] = static_cast<double>(e.details.views);
            d[u"published"_s] = e.details.published;
            d[u"live"_s] = e.details.live;
            o[u"details"_s] = d;
        }
        items.append(o);
    }
    QJsonObject root;
    root[u"version"_s] = 1;
    root[u"videos"_s] = items;
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QSaveFile f(m_file);
    if (!f.open(QIODevice::WriteOnly) || f.write(bytes) != bytes.size() || !f.commit()) {
        qCWarning(lcWatchList) << "cannot save" << m_file << f.errorString();
        return;
    }
    m_saved = bytes;
}

void WatchList::fetchInfo(const QString& id)
{
    if (m_network == nullptr || m_fetching.contains(u"i:"_s + id)) {
        return;
    }
    m_fetching.insert(u"i:"_s + id);
    QUrl oembed(u"https://www.youtube.com/oembed"_s);
    QUrlQuery q;
    q.addQueryItem(u"format"_s, u"json"_s);
    q.addQueryItem(u"url"_s, u"https://www.youtube.com/watch?v="_s + id);
    oembed.setQuery(q);
    QNetworkRequest request(oembed);
    request.setTransferTimeout(kTimeoutMs);
    QNetworkReply* reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        m_fetching.remove(u"i:"_s + id);
        const int row = indexOf(id);
        if (row < 0) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            qCInfo(lcWatchList) << "no title for" << id << reply->errorString();
            return;
        }
        const QJsonObject o = QJsonDocument::fromJson(reply->readAll()).object();
        Entry& e = m_entries[row];
        const QString title = o.value(u"title"_s).toString();
        const QString channel = o.value(u"author_name"_s).toString();
        if (!title.isEmpty()) {
            e.title = title;
        }
        if (!channel.isEmpty()) {
            e.channel = channel;
        }
        changed(row);
        save();
    });
}

void WatchList::fetchDetails(const QString& id)
{
    if (m_network == nullptr || m_fetching.contains(u"d:"_s + id)) {
        return;
    }
    m_fetching.insert(u"d:"_s + id);
    QNetworkRequest request(QUrl(u"https://www.youtube.com/watch?v="_s + id));
    request.setTransferTimeout(kTimeoutMs);
    // English numbers and dates, and past the cookie-consent page some regions get.
    request.setRawHeader("Accept-Language", "en-US,en;q=0.8");
    request.setRawHeader("Cookie", "SOCS=CAI");
    QNetworkReply* reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        m_fetching.remove(u"d:"_s + id);
        const int row = indexOf(id);
        if (row < 0) {
            return;
        }
        if (reply->error() != QNetworkReply::NoError) {
            qCInfo(lcWatchList) << "no details for" << id << reply->errorString();
            return; // tried again at the next start
        }
        const QByteArray page = reply->readAll();
        const VideoDetails d = watchPageDetails(page);
        if (d.seconds < 0 && d.views < 0 && d.published.isEmpty()) {
            qCInfo(lcWatchList) << "no details in the page for" << id << page.size() << "bytes, player response:"
                                << page.contains("ytInitialPlayerResponse") << "videoDetails:"
                                << page.contains("videoDetails") << "url:" << reply->url().toString();
            return;
        }
        Entry& e = m_entries[row];
        e.details = d;
        e.hasDetails = true;
        changed(row);
        save();
    });
}

void WatchList::fetchThumbnail(const QString& id)
{
    if (m_network == nullptr || m_fetching.contains(u"t:"_s + id)) {
        return;
    }
    m_fetching.insert(u"t:"_s + id);
    QNetworkRequest request(red::core::thumbnailUrl(id, u"mqdefault"_s));
    request.setTransferTimeout(kTimeoutMs);
    QNetworkReply* reply = m_network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, id] {
        reply->deleteLater();
        m_fetching.remove(u"t:"_s + id);
        const int row = indexOf(id);
        if (row < 0 || reply->error() != QNetworkReply::NoError) {
            return;
        }
        QImage image;
        if (!image.loadFromData(reply->readAll())) {
            return;
        }
        if (image.width() > kThumbWidth) {
            image = image.scaledToWidth(kThumbWidth, Qt::SmoothTransformation);
        }
        QDir().mkpath(QFileInfo(thumbnailPath(id)).absolutePath());
        image.save(thumbnailPath(id), "JPG", 85);
        m_thumbnails.insert(id, image);
        changed(row);
    });
}

void addWatchListActions(QMenu* menu, const QUrl& link)
{
    const QString id = WatchList::videoIdOf(link);
    if (id.isEmpty()) {
        return;
    }
    WatchList& list = WatchList::instance();
    if (list.indexOf(id) >= 0) {
        QAction* remove = menu->addAction(WatchList::tr("Remove from watch list"));
        QObject::connect(remove, &QAction::triggered, &list, [&list, id] { list.removeAt(list.indexOf(id)); });
        return;
    }
    QAction* add = menu->addAction(WatchList::tr("Add to watch list"));
    add->setToolTip(WatchList::tr("Shift+click a video link to add it"));
    QObject::connect(add, &QAction::triggered, &list, [&list, link] { list.add(link); });
}

void addVideoPageActions(QMenu* menu, QWidget* view, const QUrl& page)
{
    if (WatchList::videoIdOf(page).isEmpty()) {
        return;
    }
    // The window's "Copy video link": the canonical link, its shortcut and its "Link copied"
    // hint. Found by its shortcut, so the upstream action needs no hook of its own.
    const QKeySequence copyKeys(Qt::CTRL | Qt::SHIFT | Qt::Key_C);
    QAction* copy = nullptr;
    for (QAction* a : view->window()->findChildren<QAction*>()) {
        if (a->shortcut() == copyKeys) {
            copy = a;
            break;
        }
    }
    if (copy != nullptr) {
        menu->addAction(copy);
    } else {
        QAction* own = menu->addAction(WatchList::tr("Copy video link"));
        const QUrl clean = WatchList::cleanUrl(page);
        QObject::connect(own, &QAction::triggered, menu,
                         [clean] { QGuiApplication::clipboard()->setText(clean.toString()); });
    }
    addWatchListActions(menu, page);
    menu->addSeparator();
}

bool takeIntoWatchList(QWebEngineNewWindowRequest& request)
{
    if (request.destination() != QWebEngineNewWindowRequest::InNewWindow || !request.isUserInitiated()) {
        return false;
    }
    if (!WatchList::instance().add(request.requestedUrl())) {
        return false;
    }
    qCInfo(lcWatchList) << "shift+click -> watch list:" << request.requestedUrl();
    return true;
}

void attachWatchList(QWebEngineView* view, std::function<void(const QUrl&)> open)
{
    WatchList& list = WatchList::instance();
    QObject::connect(view, &QWebEngineView::urlChanged, &list, [&list](const QUrl& url) { list.setCurrentUrl(url); });
    QObject::connect(&list, &WatchList::openRequested, view, [open = std::move(open)](const QUrl& url) { open(url); });
    list.setCurrentUrl(view->url());
}

} // namespace redw
