// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: see component_updater.h and port/PORT.md ("Updating components").

#include "redw/component_updater.h"

#include "core/downloads/engine_spec.h"
#include "services/engine_manager.h"
#include "services/logging.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QTimer>
#include <QtEnvironmentVariables>

#include <tuple>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

using namespace Qt::StringLiterals;
using red::services::lcServices;

namespace redw {

namespace {

constexpr int kTransferTimeoutMs = 60000;
constexpr int kExtractTimeoutMs = 5 * 60 * 1000;
const QString kUserAgent = u"RedW/10 (+https://github.com/hitosu/RedW)"_s;
const QString kQuickJsApi = u"https://api.github.com/repos/quickjs-ng/quickjs/releases/latest"_s;
const QString kQuickJsAsset = u"qjs-windows-x86_64.exe"_s;
const QString kFfmpegBase = u"https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/"_s;

QString tr(const char* text)
{
    return QCoreApplication::translate("redw::ComponentUpdater", text);
}

QString engineFile(const QString& name)
{
    return QDir(red::core::engineDirectory()).filePath(name);
}

QString readText(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return QString::fromUtf8(file.readAll()).trimmed();
}

bool writeText(const QString& path, const QString& text)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(text.toUtf8());
    return file.commit();
}

bool sameFile(const QString& a, const QString& b)
{
    const QString ca = QFileInfo(a).canonicalFilePath();
    return !ca.isEmpty() && QString::compare(ca, QFileInfo(b).canonicalFilePath(), Qt::CaseInsensitive) == 0;
}

QString inUseMessage(const QString& name)
{
    return tr("%1 is in use. Wait for downloads to finish, then try again.").arg(name);
}

/// Windows' own bsdtar (Windows 10 1803+), never one found on PATH.
QString systemTar()
{
    QString system32;
#ifdef Q_OS_WIN
    wchar_t buffer[MAX_PATH];
    const UINT length = GetSystemDirectoryW(buffer, MAX_PATH);
    if (length > 0 && length < MAX_PATH) {
        system32 = QString::fromWCharArray(buffer, static_cast<qsizetype>(length));
    }
#endif
    if (system32.isEmpty()) {
        system32 = qEnvironmentVariable("SystemRoot", u"C:\\Windows"_s) + u"\\System32"_s;
    }
    return QDir::toNativeSeparators(QDir(system32).filePath(u"tar.exe"_s));
}

/// The DLLs an FFmpeg build ships (avcodec-62.dll, swscale-9.dll, …).
bool isFfmpegDll(const QString& name)
{
    static const QRegularExpression re(u"^(av|sw|postproc)[a-z]*-\\d+\\.dll$"_s,
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(name).hasMatch();
}

} // namespace

// ---- helpers -----------------------------------------------------------------

ReleaseAsset releaseAssetFromJson(const QByteArray& json, const QString& assetName)
{
    ReleaseAsset out;
    const QJsonObject release = QJsonDocument::fromJson(json).object();
    out.tag = release.value(u"tag_name"_s).toString();
    const QJsonArray assets = release.value(u"assets"_s).toArray();
    for (const auto& value : assets) {
        const QJsonObject asset = value.toObject();
        if (asset.value(u"name"_s).toString() != assetName) {
            continue;
        }
        out.url = QUrl(asset.value(u"browser_download_url"_s).toString());
        const QString digest = asset.value(u"digest"_s).toString();
        static const QRegularExpression sha(u"^sha256:([0-9a-fA-F]{64})$"_s);
        if (const auto m = sha.match(digest); m.hasMatch()) {
            out.sha256 = m.captured(1).toLower();
        }
        break;
    }
    return out;
}

QString sha256FromSums(const QByteArray& sums, const QString& name)
{
    const QStringList lines = QString::fromUtf8(sums).split(u'\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        const QStringList parts = line.simplified().split(u' ');
        if (parts.size() >= 2 && parts.first().size() == 64) {
            QString file = parts.last();
            if (file.startsWith(u'*')) {
                file.remove(0, 1);
            }
            if (file == name) {
                return parts.first().toLower();
            }
        }
    }
    return {};
}

QString newestFfmpegAsset(const QByteArray& sums)
{
    static const QRegularExpression re(u"^ffmpeg-n(\\d+)\\.(\\d+)-latest-win64-gpl-shared-\\1\\.\\2\\.zip$"_s);
    QString best;
    std::tuple<int, int> bestVersion{-1, -1};
    const QStringList lines = QString::fromUtf8(sums).split(u'\n', Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        QString name = line.simplified().section(u' ', -1);
        if (name.startsWith(u'*')) {
            name.remove(0, 1);
        }
        const auto m = re.match(name);
        if (!m.hasMatch()) {
            continue;
        }
        const std::tuple<int, int> version{m.captured(1).toInt(), m.captured(2).toInt()};
        if (version > bestVersion) {
            bestVersion = version;
            best = name;
        }
    }
    return best;
}

QString ffmpegVersionLabel(const QString& assetName)
{
    static const QRegularExpression re(u"^ffmpeg-(n\\d+\\.\\d+)-"_s);
    const auto m = re.match(assetName);
    return m.hasMatch() ? m.captured(1) : assetName;
}

QString sha256OfFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&file)) {
        return {};
    }
    return QString::fromLatin1(hash.result().toHex());
}

bool isFileInUse(const QString& path)
{
    if (!QFileInfo::exists(path)) {
        return false;
    }
    // Windows refuses write access to a running executable or a loaded DLL.
    QFile file(path);
    return !file.open(QIODevice::ReadWrite | QIODevice::ExistingOnly);
}

QString replaceFiles(const QList<FileReplacement>& files)
{
    for (const FileReplacement& f : files) {
        if (isFileInUse(f.target)) {
            return inUseMessage(QFileInfo(f.target).fileName());
        }
    }
    const auto dropStaged = [&files] {
        for (const FileReplacement& f : files) {
            QFile::remove(f.target + u".new"_s);
        }
    };
    for (const FileReplacement& f : files) {
        QFile::remove(f.target + u".new"_s);
        if (!QFile::copy(f.source, f.target + u".new"_s)) {
            dropStaged();
            return tr("Cannot write %1.").arg(QDir::toNativeSeparators(f.target));
        }
    }
    // (index, the target existed before) of every file already swapped.
    QList<std::pair<qsizetype, bool>> swapped;
    const auto rollBack = [&files, &swapped] {
        for (auto it = swapped.crbegin(); it != swapped.crend(); ++it) {
            const QString& target = files.at(it->first).target;
            QFile::remove(target);
            if (it->second) {
                QFile::rename(target + u".old"_s, target);
            }
        }
    };
    for (qsizetype i = 0; i < files.size(); ++i) {
        const QString& target = files.at(i).target;
        const bool existed = QFileInfo::exists(target);
        QFile::remove(target + u".old"_s);
        if (existed && !QFile::rename(target, target + u".old"_s)) {
            rollBack();
            dropStaged();
            return inUseMessage(QFileInfo(target).fileName());
        }
        if (!QFile::rename(target + u".new"_s, target)) {
            if (existed) {
                QFile::rename(target + u".old"_s, target);
            }
            rollBack();
            dropStaged();
            return tr("Cannot replace %1.").arg(QDir::toNativeSeparators(target));
        }
        swapped.append({i, existed});
    }
    for (const FileReplacement& f : files) {
        QFile::remove(f.target + u".old"_s); // best effort; a leftover is removed next time
    }
    return {};
}

// ---- ComponentUpdater ------------------------------------------------------------

ComponentUpdater::ComponentUpdater(red::services::EngineManager& engine, QObject* parent)
    : QObject(parent)
    , m_engine(engine)
    , m_network(new QNetworkAccessManager(this))
{
    m_network->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    m_network->setTransferTimeout(kTransferTimeoutMs);
    connect(&m_engine, &red::services::EngineManager::statusChanged, this,
            [this](const red::services::EngineManager::Status& s) {
                if (m_waitingForEngine && !s.isBusy()) {
                    m_waitingForEngine = false;
                    if (s.state == red::services::EngineManager::State::Error) {
                        m_ytdlpError = s.error;
                        m_errors.append(s.error);
                    }
                    QTimer::singleShot(0, this, &ComponentUpdater::runNext);
                }
                Q_EMIT changed();
            });
}

ComponentUpdater::~ComponentUpdater()
{
    // Stop the tar process before the work directory it writes into goes away.
    if (m_tar != nullptr) {
        m_tar->disconnect(this);
        m_tar->kill();
        m_tar->waitForFinished(3000);
    }
}

ComponentUpdater::Info ComponentUpdater::info(Component component) const
{
    switch (component) {
    case Component::YtDlp:
        return ytdlpInfo();
    case Component::QuickJs:
        return m_qjs;
    case Component::Ffmpeg:
        return m_ffmpeg;
    }
    return {};
}

ComponentUpdater::Info ComponentUpdater::ytdlpInfo() const
{
    const red::services::EngineManager::Status& s = m_engine.status();
    Info i;
    i.installed = s.ytdlpVersion;
    i.latest = s.latestVersion;
    if (s.systemYtdlp) {
        i.phase = Phase::External;
        i.installed = tr("system");
        i.path = s.ytdlpPath;
    } else if (s.isBusy()) {
        i.phase = Phase::Updating;
        i.message = s.stepLabel;
        i.progress = s.progress;
    } else if (!m_ytdlpError.isEmpty()) {
        i.phase = Phase::Failed;
        i.message = m_ytdlpError;
    } else if (s.checkingForUpdates) {
        i.phase = Phase::Checking;
    } else if (s.ytdlpPath.isEmpty()) {
        i.phase = Phase::UpdateAvailable;
    } else if (m_ytdlpChecked && !s.checkError.isEmpty()) {
        i.phase = Phase::Failed;
        i.message = tr("Could not check for updates: %1").arg(s.checkError);
    } else if (s.updateAvailable) {
        i.phase = Phase::UpdateAvailable;
    } else if (m_ytdlpChecked && !s.latestVersion.isEmpty()) {
        i.phase = Phase::UpToDate;
    } else if (m_ytdlpChecked && s.checkError.isEmpty() && !s.ytdlpVersion.isEmpty()) {
        // Installed just now (first run): the install fetched the latest release, and
        // EngineManager does not look the tag up again.
        i.phase = Phase::UpToDate;
        i.latest = s.ytdlpVersion;
    }
    return i;
}

bool ComponentUpdater::isBusy() const
{
    const Phase y = ytdlpInfo().phase;
    return m_updating || m_engine.status().isBusy() || y == Phase::Checking || m_qjs.phase == Phase::Checking ||
           m_ffmpeg.phase == Phase::Checking;
}

bool ComponentUpdater::hasUpdates() const
{
    return ytdlpInfo().phase == Phase::UpdateAvailable || m_qjs.phase == Phase::UpdateAvailable ||
           m_ffmpeg.phase == Phase::UpdateAvailable;
}

bool ComponentUpdater::canInstallBundledFfmpeg() const
{
    return m_ffmpeg.phase == Phase::External && !m_ffmpeg.latest.isEmpty() && !m_ffmpegSha.isEmpty();
}

void ComponentUpdater::check()
{
    if (isBusy()) {
        return;
    }
    m_ytdlpError.clear();
    m_ytdlpChecked = true;
    m_engine.checkForUpdates(true);
    checkQuickJs();
    checkFfmpeg();
    Q_EMIT changed();
}

QNetworkReply* ComponentUpdater::get(const QUrl& url, const QByteArray& accept)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, kUserAgent);
    if (!accept.isEmpty()) {
        request.setRawHeader("Accept", accept);
    }
    return m_network->get(request);
}

void ComponentUpdater::checkQuickJs()
{
    m_qjs = {};
    const QString exe = engineFile(u"qjs.exe"_s);
    if (QFileInfo::exists(exe)) {
        const QString version = readText(engineFile(u"qjs.version"_s));
        m_qjs.installed = version.isEmpty() ? tr("unknown") : version;
    } else if (const QString runtime = m_engine.status().jsRuntime; !runtime.isEmpty()) {
        m_qjs.phase = Phase::External;
        m_qjs.installed = red::core::jsRuntimeLabel(runtime);
        m_qjs.path = runtime.section(u':', 1);
        return;
    }
    m_qjs.phase = Phase::Checking;
    QNetworkReply* reply = get(QUrl(kQuickJsApi), "application/vnd.github+json");
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            failStep(m_qjs, tr("Could not check for updates: %1").arg(reply->errorString()));
            return;
        }
        m_qjsRelease = releaseAssetFromJson(reply->readAll(), kQuickJsAsset);
        m_qjs.latest = m_qjsRelease.tag;
        if (m_qjsRelease.tag.isEmpty() || m_qjsRelease.url.isEmpty()) {
            failStep(m_qjs, tr("The latest release has no %1.").arg(kQuickJsAsset));
        } else if (m_qjsRelease.sha256.isEmpty()) {
            failStep(m_qjs, tr("The latest release publishes no checksum for %1.").arg(kQuickJsAsset));
        } else {
            m_qjs.phase = m_qjs.installed == m_qjsRelease.tag ? Phase::UpToDate : Phase::UpdateAvailable;
            Q_EMIT changed();
        }
    });
}

void ComponentUpdater::checkFfmpeg()
{
    m_ffmpeg = {};
    m_ffmpegSha.clear();
    const QString version = readText(engineFile(u"ffmpeg.version"_s));
    const QString inUse = m_engine.status().ffmpegPath;
    const QString ours = engineFile(u"ffmpeg.exe"_s);
    m_ffmpegExternal = version.isEmpty() && !inUse.isEmpty() && !sameFile(inUse, ours);
    if (m_ffmpegExternal) {
        m_ffmpeg.installed = tr("system");
        m_ffmpeg.path = inUse;
    } else if (!version.isEmpty()) {
        m_ffmpeg.installed = version;
    } else if (QFileInfo::exists(ours)) {
        m_ffmpeg.installed = tr("unknown");
    }
    m_ffmpeg.phase = Phase::Checking;
    QNetworkReply* reply = get(QUrl(kFfmpegBase + u"checksums.sha256"_s));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            failStep(m_ffmpeg, tr("Could not check for updates: %1").arg(reply->errorString()));
            return;
        }
        const QByteArray sums = reply->readAll();
        const QString asset = newestFfmpegAsset(sums);
        m_ffmpegSha = sha256FromSums(sums, asset);
        if (asset.isEmpty() || m_ffmpegSha.isEmpty()) {
            failStep(m_ffmpeg, tr("The build server lists no Windows FFmpeg build."));
            return;
        }
        m_ffmpeg.latest = asset;
        m_ffmpeg.phase = m_ffmpegExternal                 ? Phase::External
                         : m_ffmpeg.installed == asset ? Phase::UpToDate
                                                       : Phase::UpdateAvailable;
        Q_EMIT changed();
    });
}

void ComponentUpdater::failStep(Info& info, const QString& error)
{
    qCWarning(lcServices) << "component update:" << error;
    info.phase = Phase::Failed;
    info.message = error;
    info.progress = -1;
    if (m_updating) {
        m_errors.append(error);
        QTimer::singleShot(0, this, &ComponentUpdater::runNext);
    }
    Q_EMIT changed();
}

void ComponentUpdater::stepDone(Info& info, const QString& version)
{
    qCInfo(lcServices) << "component updated to" << version;
    info.phase = Phase::UpToDate;
    info.installed = version;
    info.message.clear();
    info.progress = -1;
    Q_EMIT changed();
    QTimer::singleShot(0, this, &ComponentUpdater::runNext);
}

// ---- updating ------------------------------------------------------------------

void ComponentUpdater::updateAll()
{
    QList<Component> queue;
    // Ours first: a yt-dlp first install needs FFmpeg present to finish.
    if (m_qjs.phase == Phase::UpdateAvailable) {
        queue.append(Component::QuickJs);
    }
    if (m_ffmpeg.phase == Phase::UpdateAvailable) {
        queue.append(Component::Ffmpeg);
    }
    if (ytdlpInfo().phase == Phase::UpdateAvailable) {
        queue.append(Component::YtDlp);
    }
    start(queue);
}

void ComponentUpdater::installBundledFfmpeg()
{
    if (canInstallBundledFfmpeg()) {
        start({Component::Ffmpeg});
    }
}

void ComponentUpdater::start(const QList<Component>& queue)
{
    if (isBusy() || queue.isEmpty()) {
        return;
    }
    m_work = std::make_unique<QTemporaryDir>(engineFile(u"update-XXXXXX"_s));
    if (!m_work->isValid()) {
        m_work.reset();
        Q_EMIT finished(tr("Cannot write to %1.").arg(QDir::toNativeSeparators(red::core::engineDirectory())));
        return;
    }
    m_updating = true;
    m_errors.clear();
    m_ytdlpError.clear();
    m_queue = queue;
    Q_EMIT changed();
    runNext();
}

void ComponentUpdater::runNext()
{
    if (!m_updating) {
        return;
    }
    if (m_queue.isEmpty()) {
        m_updating = false;
        m_work.reset();
        m_engine.initialize(); // re-detect: the app picks up the new binaries
        Q_EMIT changed();
        Q_EMIT finished(m_errors.join(u'\n'));
        return;
    }
    switch (m_queue.takeFirst()) {
    case Component::YtDlp:
        updateYtdlp();
        break;
    case Component::QuickJs:
        updateQuickJs();
        break;
    case Component::Ffmpeg:
        updateFfmpeg();
        break;
    }
}

void ComponentUpdater::updateYtdlp()
{
    const red::services::EngineManager::Status& s = m_engine.status();
    if (isFileInUse(s.ytdlpPath)) {
        m_ytdlpError = inUseMessage(QFileInfo(s.ytdlpPath).fileName());
        m_errors.append(m_ytdlpError);
        QTimer::singleShot(0, this, &ComponentUpdater::runNext);
        return;
    }
    m_waitingForEngine = true;
    if (s.ytdlpPath.isEmpty()) {
        m_engine.install();
    } else {
        m_engine.update();
    }
    if (!m_engine.status().isBusy()) { // it had nothing to do
        m_waitingForEngine = false;
        QTimer::singleShot(0, this, &ComponentUpdater::runNext);
    }
}

void ComponentUpdater::download(const QUrl& url, const QString& path, Info& info,
                                const std::function<void(const QString&)>& then)
{
    m_file = std::make_unique<QFile>(path);
    if (!m_file->open(QIODevice::WriteOnly)) {
        then(tr("Cannot write %1.").arg(QDir::toNativeSeparators(path)));
        return;
    }
    info.phase = Phase::Updating;
    info.message = tr("Downloading…");
    info.progress = 0;
    Q_EMIT changed();
    QNetworkReply* reply = m_download = get(url);
    connect(reply, &QNetworkReply::readyRead, this, [this, reply] { m_file->write(reply->readAll()); });
    connect(reply, &QNetworkReply::downloadProgress, this, [this, &info](qint64 received, qint64 total) {
        if (total > 0) {
            info.progress = static_cast<double>(received) / static_cast<double>(total);
            Q_EMIT changed();
        }
    });
    connect(reply, &QNetworkReply::finished, this, [this, reply, then] {
        reply->deleteLater();
        m_download = nullptr;
        m_file->write(reply->readAll());
        const bool written = m_file->flush();
        m_file.reset();
        if (reply->error() != QNetworkReply::NoError) {
            then(tr("Download failed: %1").arg(reply->errorString()));
        } else {
            then(written ? QString() : tr("Cannot write the download."));
        }
    });
}

void ComponentUpdater::updateQuickJs()
{
    const QString path = m_work->filePath(u"qjs.exe"_s);
    download(m_qjsRelease.url, path, m_qjs, [this, path](const QString& error) {
        if (!error.isEmpty()) {
            failStep(m_qjs, error);
            return;
        }
        if (m_qjsRelease.sha256.isEmpty() || sha256OfFile(path) != m_qjsRelease.sha256) {
            failStep(m_qjs, tr("Checksum mismatch for %1; nothing was changed.").arg(kQuickJsAsset));
            return;
        }
        if (const QString e = replaceFiles({{path, engineFile(u"qjs.exe"_s)}}); !e.isEmpty()) {
            failStep(m_qjs, e);
            return;
        }
        writeText(engineFile(u"qjs.version"_s), m_qjsRelease.tag);
        stepDone(m_qjs, m_qjsRelease.tag);
    });
}

void ComponentUpdater::updateFfmpeg()
{
    const QString path = m_work->filePath(m_ffmpeg.latest);
    download(QUrl(kFfmpegBase + m_ffmpeg.latest), path, m_ffmpeg, [this, path](const QString& error) {
        if (!error.isEmpty()) {
            failStep(m_ffmpeg, error);
            return;
        }
        m_ffmpeg.message = tr("Verifying…");
        m_ffmpeg.progress = -1;
        Q_EMIT changed();
        // Verified before anything is unpacked.
        if (m_ffmpegSha.isEmpty() || sha256OfFile(path) != m_ffmpegSha) {
            failStep(m_ffmpeg, tr("Checksum mismatch for %1; nothing was changed.").arg(m_ffmpeg.latest));
            return;
        }
        installFfmpeg(path);
    });
}

void ComponentUpdater::installFfmpeg(const QString& zipPath)
{
    m_ffmpeg.message = tr("Unpacking…");
    Q_EMIT changed();
    const QString outDir = m_work->filePath(u"x"_s);
    QDir().mkpath(outDir);
    // Qt has no public zip API; Windows 10+ ships bsdtar, which reads zip archives.
    const QString tar = systemTar();
    if (!QFileInfo::exists(tar)) {
        failStep(m_ffmpeg, tr("%1 is missing; it ships with Windows 10 (1803) and later and is needed "
                              "to unpack FFmpeg.")
                               .arg(tar));
        return;
    }
    m_tar = new QProcess(this);
    m_tar->setProcessChannelMode(QProcess::MergedChannels);
    auto* timeout = new QTimer(m_tar);
    timeout->setSingleShot(true);
    connect(timeout, &QTimer::timeout, m_tar, &QProcess::kill);
    connect(m_tar, &QProcess::finished, this, [this, outDir](int code, QProcess::ExitStatus status) {
        const QString output = QString::fromLocal8Bit(m_tar->readAll()).trimmed();
        m_tar->deleteLater();
        m_tar = nullptr;
        if (status != QProcess::NormalExit || code != 0) {
            failStep(m_ffmpeg, tr("Could not unpack the download: %1").arg(output));
            return;
        }
        finishFfmpeg(outDir);
    });
    connect(m_tar, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart && m_tar != nullptr) {
            m_tar->deleteLater();
            m_tar = nullptr;
            failStep(m_ffmpeg, tr("Could not run tar.exe to unpack the download."));
        }
    });
    timeout->start(kExtractTimeoutMs);
    m_tar->start(tar, {u"-xf"_s, QDir::toNativeSeparators(zipPath), u"-C"_s,
                                                  QDir::toNativeSeparators(outDir)});
}

void ComponentUpdater::finishFfmpeg(const QString& extractDir)
{
    QString bin;
    QDirIterator it(extractDir, {u"ffmpeg.exe"_s}, QDir::Files, QDirIterator::Subdirectories);
    if (it.hasNext()) {
        bin = QFileInfo(it.next()).absolutePath();
    }
    const QDir binDir(bin);
    if (bin.isEmpty() || !binDir.exists(u"ffprobe.exe"_s)) {
        failStep(m_ffmpeg, tr("The download has no ffmpeg.exe and ffprobe.exe."));
        return;
    }
    QList<FileReplacement> files;
    QStringList names{u"ffmpeg.exe"_s, u"ffprobe.exe"_s};
    names += binDir.entryList({u"*.dll"_s}, QDir::Files);
    for (const QString& name : std::as_const(names)) {
        files.append({binDir.filePath(name), engineFile(name)});
    }
    if (const QString e = replaceFiles(files); !e.isEmpty()) {
        failStep(m_ffmpeg, e);
        return;
    }
    // A new major version renames its DLLs (avcodec-61 → avcodec-62): drop the old ones.
    const QStringList present = QDir(red::core::engineDirectory()).entryList({u"*.dll"_s}, QDir::Files);
    for (const QString& name : present) {
        if (isFfmpegDll(name) && !names.contains(name, Qt::CaseInsensitive)) {
            QFile::remove(engineFile(name));
        }
    }
    writeText(engineFile(u"ffmpeg.version"_s), m_ffmpeg.latest);
    m_ffmpegExternal = false;
    m_ffmpeg.path.clear();
    stepDone(m_ffmpeg, m_ffmpeg.latest);
}

} // namespace redw
