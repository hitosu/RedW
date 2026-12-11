// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: "Update components…" (port/PORT.md). Updates the download tools RedW keeps in
// core::engineDirectory() (portable: <exe>\data\app\engine), in place:
//   yt-dlp    through upstream's EngineManager (checkForUpdates / update);
//   QuickJS   qjs.exe + qjs.version, github.com/quickjs-ng/quickjs latest release, SHA-256
//             from the release API's asset digest;
//   FFmpeg    ffmpeg.exe, ffprobe.exe, the DLLs + ffmpeg.version (the asset name), the newest
//             "nX.Y-latest-win64-gpl-shared" build of github.com/BtbN/FFmpeg-Builds, SHA-256
//             from its checksums.sha256.
// Mirrors port/windows/fetch-deps.py, which seeds the same files at build time.

#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

class QFile;
class QNetworkAccessManager;
class QNetworkReply;
class QProcess;
class QTemporaryDir;

namespace red::services {
class EngineManager;
}

namespace redw {

/// A release asset as the GitHub releases API describes it.
struct ReleaseAsset
{
    QString tag;
    QUrl url;
    QString sha256; ///< lower-case hex; empty when the release publishes no digest
};

/// The asset \a assetName of a GitHub "releases/latest" API answer.
[[nodiscard]] ReleaseAsset releaseAssetFromJson(const QByteArray& json, const QString& assetName);
/// The newest "ffmpeg-nX.Y-latest-win64-gpl-shared-X.Y.zip" listed in a checksums file.
[[nodiscard]] QString newestFfmpegAsset(const QByteArray& sums);
/// The SHA-256 a "<hex>  [*]<name>" checksums file lists for \a name (lower case), or empty.
[[nodiscard]] QString sha256FromSums(const QByteArray& sums, const QString& name);
/// "n9.1" for "ffmpeg-n9.1-latest-win64-gpl-shared-9.1.zip"; other names as they are.
[[nodiscard]] QString ffmpegVersionLabel(const QString& assetName);
/// Lower-case hex SHA-256 of a file, or empty when it cannot be read.
[[nodiscard]] QString sha256OfFile(const QString& path);
/// The file exists and cannot be opened for writing (a running exe or a loaded DLL).
[[nodiscard]] bool isFileInUse(const QString& path);

struct FileReplacement
{
    QString source;
    QString target;
};

/// Replaces every target with its source, all or nothing: copies to <target>.new, renames
/// the old file to <target>.old, the new one into place, then deletes the .old copies. Any
/// failure (a file in use) restores the old files. Returns an error message, or empty.
[[nodiscard]] QString replaceFiles(const QList<FileReplacement>& files);

/// Checks and updates the three components; the UI (UpdateComponentsDialog) only renders it.
class ComponentUpdater : public QObject
{
    Q_OBJECT
    Q_DISABLE_COPY_MOVE(ComponentUpdater)

public:
    enum class Component
    {
        YtDlp,
        QuickJs,
        Ffmpeg,
    };
    enum class Phase
    {
        Unknown,         ///< not checked yet
        Checking,
        UpToDate,
        UpdateAvailable, ///< also: not installed, can be installed
        External,        ///< the system's copy is in use; RedW does not manage it
        Updating,
        Failed,
    };
    struct Info
    {
        Phase phase = Phase::Unknown;
        QString installed; ///< version, "unknown", or empty when not installed
        QString latest;
        QString message;   ///< what is going on, or why it failed
        QString path;      ///< the system copy in use (External)
        double progress = -1;
    };

    explicit ComponentUpdater(red::services::EngineManager& engine, QObject* parent = nullptr);
    ~ComponentUpdater() override;

    [[nodiscard]] Info info(Component component) const;
    [[nodiscard]] bool isBusy() const;
    [[nodiscard]] bool hasUpdates() const;
    /// FFmpeg comes from the system, and a bundled copy can be installed.
    [[nodiscard]] bool canInstallBundledFfmpeg() const;

    void check();
    /// Updates every component that has an update.
    void updateAll();
    /// Installs RedW's own FFmpeg into the engine directory (it is found before PATH).
    void installBundledFfmpeg();

Q_SIGNALS:
    void changed();
    /// An update run ended; \a error is empty when everything went well.
    void finished(const QString& error);

private:
    [[nodiscard]] Info ytdlpInfo() const;
    void checkQuickJs();
    void checkFfmpeg();
    void start(const QList<Component>& queue);
    void runNext();
    void updateYtdlp();
    void updateQuickJs();
    void updateFfmpeg();
    void installFfmpeg(const QString& zipPath);
    void finishFfmpeg(const QString& extractDir);
    void failStep(Info& info, const QString& error);
    void stepDone(Info& info, const QString& version);
    QNetworkReply* get(const QUrl& url, const QByteArray& accept = {});
    void download(const QUrl& url, const QString& path, Info& info,
                  const std::function<void(const QString& error)>& then);

    red::services::EngineManager& m_engine;
    QNetworkAccessManager* m_network;
    Info m_qjs;
    Info m_ffmpeg;
    ReleaseAsset m_qjsRelease;
    QString m_ffmpegSha;
    bool m_ffmpegExternal = false;
    bool m_ytdlpChecked = false;
    QString m_ytdlpError;
    bool m_updating = false;
    bool m_waitingForEngine = false;
    QList<Component> m_queue;
    QStringList m_errors;
    std::unique_ptr<QTemporaryDir> m_work;
    std::unique_ptr<QFile> m_file;
    QNetworkReply* m_download = nullptr;
    QProcess* m_tar = nullptr;
};

} // namespace redw
