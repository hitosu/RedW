// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: MprisService on Windows (port/PORT.md, "Status and roadmap").
// The page's playback goes to the System Media Transport Controls: the media overlay
// (volume / lock screen flyout), hardware media keys, Bluetooth headset buttons. A
// Windows.Media.Playback.MediaPlayer with its command manager off provides the SMTC
// object for a desktop app without a window handle; RedW drives it by hand
// ("Manual control of the System Media Transport Controls"). SMTC events arrive on
// worker threads and are posted to this object's thread.
// The thumbnail: Windows does not fetch a web URL for a desktop app's SMTC, so RedW
// downloads the picture itself and hands Windows the bytes as a stream.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Playback.h>
#include <winrt/Windows.Media.h>
#include <winrt/Windows.Storage.Streams.h>

#include <shcore.h>
#include <shlwapi.h>

#include "platform/logging.h"
#include "platform/mpris_service.h"

#include <QBuffer>
#include <QElapsedTimer>
#include <QImage>
#include <QRegularExpression>
#include <QMetaObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QStandardPaths>
#include <QUrl>

#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>

using namespace Qt::StringLiterals;
namespace wm = winrt::Windows::Media;
namespace wf = winrt::Windows::Foundation;

namespace red::platform {

namespace {

wf::TimeSpan toTimeSpan(double seconds)
{
    return std::chrono::duration_cast<wf::TimeSpan>(std::chrono::duration<double>(std::max(0.0, seconds)));
}

/// What the SMTC event handlers post to: they run on worker threads and may still be
/// running while the service is destroyed, so the destructor clears `object` under the
/// mutex first and a handler posts to a live object or not at all.
struct EventTarget
{
    std::mutex mutex;
    QObject* object = nullptr;
};

class SmtcService : public MprisService
{
public:
    explicit SmtcService(QObject* parent)
        : MprisService(parent)
        , m_target(std::make_shared<EventTarget>())
    {
        m_target->object = this;
        m_clock.start();
        try {
            m_player = wm::Playback::MediaPlayer();
            m_player.CommandManager().IsEnabled(false);
            m_smtc = m_player.SystemMediaTransportControls();
            m_smtc.IsEnabled(false);
            m_smtc.IsStopEnabled(false);
            m_smtc.IsFastForwardEnabled(false);
            m_smtc.IsRewindEnabled(false);
            const std::shared_ptr<EventTarget> self = m_target;
            m_buttonToken = m_smtc.ButtonPressed(
                [self](const wm::SystemMediaTransportControls&,
                       const wm::SystemMediaTransportControlsButtonPressedEventArgs& args) {
                    QString command;
                    switch (args.Button()) {
                    case wm::SystemMediaTransportControlsButton::Play:
                        command = u"play"_s;
                        break;
                    case wm::SystemMediaTransportControlsButton::Pause:
                        command = u"pause"_s;
                        break;
                    case wm::SystemMediaTransportControlsButton::Stop:
                        command = u"stop"_s;
                        break;
                    case wm::SystemMediaTransportControlsButton::Next:
                        command = u"next"_s;
                        break;
                    case wm::SystemMediaTransportControlsButton::Previous:
                        command = u"previous"_s;
                        break;
                    default:
                        return;
                    }
                    post(self, command, 0);
                });
            m_seekToken = m_smtc.PlaybackPositionChangeRequested(
                [self](const wm::SystemMediaTransportControls&,
                       const wm::PlaybackPositionChangeRequestedEventArgs& args) {
                    const double seconds =
                        std::chrono::duration<double>(args.RequestedPlaybackPosition()).count();
                    post(self, u"seek"_s, seconds);
                });
            m_registered = true;
            qCInfo(lcPlatform) << "media controls: system media transport controls ready";
        } catch (const winrt::hresult_error& e) {
            qCWarning(lcPlatform) << "media controls unavailable:" << QString::fromWCharArray(e.message().c_str());
            m_smtc = nullptr;
            m_player = nullptr;
        }
    }

    ~SmtcService() override
    {
        {
            const std::lock_guard lock(m_target->mutex);
            m_target->object = nullptr;
        }
        if (!m_smtc) {
            return;
        }
        try {
            m_smtc.ButtonPressed(m_buttonToken);
            m_smtc.PlaybackPositionChangeRequested(m_seekToken);
            m_smtc.DisplayUpdater().ClearAll();
            m_smtc.IsEnabled(false);
            m_player.Close();
        } catch (const winrt::hresult_error&) {
        }
    }

    void setMediaState(const core::MediaState& state) override
    {
        const bool trackChanged = state.videoId != m_state.videoId || state.title != m_state.title ||
                                  state.artist != m_state.artist || state.album != m_state.album ||
                                  state.artwork != m_state.artwork || !m_shown;
        const bool statusChanged = state.playback != m_state.playback || !m_shown;
        const double expected =
            m_state.position + (m_state.isPlaying()
                                    ? static_cast<double>(state.reportedAtMs - m_state.reportedAtMs) / 1000.0
                                    : 0.0);
        const bool seeked = std::abs(state.position - expected) > 1.5;
        const bool timelineChanged = !qFuzzyCompare(state.duration + 1, m_state.duration + 1) ||
                                     state.live != m_state.live;
        m_state = state;
        if (!m_smtc) {
            return;
        }
        try {
            if (!state.hasMedia()) {
                if (m_shown) {
                    m_smtc.PlaybackStatus(wm::MediaPlaybackStatus::Closed);
                    m_smtc.DisplayUpdater().ClearAll();
                    m_smtc.DisplayUpdater().Update();
                    m_smtc.IsEnabled(false);
                    m_shown = false;
                }
                return;
            }
            if (!m_shown) {
                m_smtc.IsEnabled(true);
            }
            m_smtc.IsPlayEnabled(true);
            m_smtc.IsPauseEnabled(true);
            m_smtc.IsNextEnabled(state.canGoNext);
            m_smtc.IsPreviousEnabled(state.canGoPrevious);
            if (trackChanged) {
                updateDisplay();
            }
            if (statusChanged) {
                m_smtc.PlaybackStatus(state.isPlaying() ? wm::MediaPlaybackStatus::Playing
                                                        : wm::MediaPlaybackStatus::Paused);
            }
            if (trackChanged || statusChanged || seeked || timelineChanged) {
                updateTimeline();
            }
            m_shown = true;
        } catch (const winrt::hresult_error& e) {
            qCWarning(lcPlatform) << "media controls update failed:"
                                  << QString::fromWCharArray(e.message().c_str());
        }
    }

    [[nodiscard]] bool isRegistered() const override { return m_registered; }

private:
    static void post(const std::shared_ptr<EventTarget>& target, const QString& command, double argument)
    {
        const std::lock_guard lock(target->mutex);
        if (target->object == nullptr) {
            return;
        }
        auto* service = static_cast<SmtcService*>(target->object);
        QMetaObject::invokeMethod(
            service, [service, command, argument] { Q_EMIT service->commandRequested(command, argument); },
            Qt::QueuedConnection);
    }

    void updateDisplay()
    {
        auto updater = m_smtc.DisplayUpdater();
        updater.ClearAll();
        const winrt::hstring title(m_state.title.toStdWString());
        const winrt::hstring artist(m_state.artist.toStdWString());
        // Music for videos too, like Chromium: the overlay shows a Music item's artist (the
        // channel) under the title, and the media session API reports it; a Video item's
        // subtitle is neither shown nor reported.
        updater.Type(wm::MediaPlaybackType::Music);
        updater.MusicProperties().Title(title);
        updater.MusicProperties().Artist(artist);
        if (!m_state.album.isEmpty()) { // YouTube Music
            updater.MusicProperties().AlbumTitle(winrt::hstring(m_state.album.toStdWString()));
        }
        if (m_state.artwork == m_artworkUrl && !m_artwork.isEmpty()) {
            setThumbnail(updater, m_artwork);
        } else if (m_state.artwork != m_artworkUrl) {
            fetchArtwork(m_state.artwork);
        }
        updater.Update();
    }

    /// Downloads the thumbnail (https from the page; file for the test) and shows it when
    /// it arrives, unless the track has changed meanwhile.
    /// `url` is fetched; `key` is the page's artwork URL it stands for (the fallback's key
    /// is the original URL, so the result still belongs to the current track).
    void fetchArtwork(const QString& url, const QString& key = {})
    {
        const QString owner = key.isEmpty() ? url : key;
        m_artworkUrl = owner;
        m_artwork.clear();
        if (m_artworkReply != nullptr) {
            m_artworkReply->abort();
        }
        // The URL comes from the page: https only (a file:// URL could name a UNC share and
        // make Windows authenticate to it). Local files only for the test, without hosts.
        const QUrl target(url);
        const bool testFile = QStandardPaths::isTestModeEnabled() && target.isLocalFile() &&
                              target.host().isEmpty() && !target.toLocalFile().startsWith(u"//"_s);
        if (target.scheme() != u"https"_s && !testFile) {
            return;
        }
        if (m_network == nullptr) {
            m_network = new QNetworkAccessManager(this);
        }
        QNetworkRequest request(target);
        request.setTransferTimeout(15000);
        request.setMaximumRedirectsAllowed(3);
        request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
        QNetworkReply* reply = m_network->get(request);
        m_artworkReply = reply;
        connect(reply, &QNetworkReply::finished, this, [this, reply, url = owner] {
            reply->deleteLater();
            if (m_artworkReply == reply) {
                m_artworkReply = nullptr;
            }
            if (reply->error() == QNetworkReply::OperationCanceledError || url != m_artworkUrl ||
                !m_smtc || url != m_state.artwork) {
                return;
            }
            QByteArray bytes;
            if (reply->error() == QNetworkReply::NoError) {
                bytes = reply->read(8 * 1024 * 1024);
            } else {
                qCDebug(lcPlatform) << "media controls: artwork not loaded:" << reply->errorString();
            }
            // YouTube hands out WebP, which neither Qt (no plugin deployed) nor Windows
            // without the WebP extension decodes: fall back to the video's JPEG thumbnail.
            // What Qt decodes goes to Windows as PNG, which it always reads.
            QImage image;
            if (bytes.isEmpty() || !image.loadFromData(bytes) || image.isNull()) {
                const QUrl fallback = jpegFallback();
                if (fallback.isValid() && fallback != reply->request().url()) {
                    qCDebug(lcPlatform) << "media controls: artwork not decodable, trying" << fallback;
                    fetchArtwork(fallback.toString(), url);
                } else {
                    qCDebug(lcPlatform) << "media controls: artwork not decodable:" << url;
                }
                return;
            }
            if (image.width() > 600) {
                image = image.scaledToWidth(600, Qt::SmoothTransformation);
            }
            QByteArray png;
            QBuffer buffer(&png);
            buffer.open(QIODevice::WriteOnly);
            image.save(&buffer, "PNG");
            m_artwork = png;
            qCDebug(lcPlatform) << "media controls: artwork" << image.size() << "from" << reply->url();
            try {
                auto updater = m_smtc.DisplayUpdater();
                if (setThumbnail(updater, m_artwork)) {
                    updater.Update();
                }
            } catch (const winrt::hresult_error& e) {
                qCWarning(lcPlatform) << "media controls: artwork failed:"
                                      << QString::fromWCharArray(e.message().c_str());
            }
        });
    }

    /// The video's medium JPEG thumbnail on YouTube's image host (needs the video id).
    [[nodiscard]] QUrl jpegFallback() const
    {
        static const QRegularExpression id(u"^[A-Za-z0-9_-]{11}$"_s);
        if (!id.match(m_state.videoId).hasMatch()) {
            return {};
        }
        return QUrl(u"https://i.ytimg.com/vi/%1/hqdefault.jpg"_s.arg(m_state.videoId));
    }

    /// An in-memory stream over the picture's bytes (JPEG, PNG or WebP: Windows decodes it).
    static bool setThumbnail(const wm::SystemMediaTransportControlsDisplayUpdater& updater, const QByteArray& bytes)
    {
        IStream* memory = SHCreateMemStream(reinterpret_cast<const BYTE*>(bytes.constData()),
                                            static_cast<UINT>(bytes.size()));
        if (memory == nullptr) {
            return false;
        }
        winrt::Windows::Storage::Streams::IRandomAccessStream stream{nullptr};
        const HRESULT hr = CreateRandomAccessStreamOverStream(
            memory, BSOS_DEFAULT, winrt::guid_of<winrt::Windows::Storage::Streams::IRandomAccessStream>(),
            winrt::put_abi(stream));
        memory->Release();
        if (FAILED(hr) || !stream) {
            return false;
        }
        updater.Thumbnail(winrt::Windows::Storage::Streams::RandomAccessStreamReference::CreateFromStream(stream));
        return true;
    }

    void updateTimeline()
    {
        wm::SystemMediaTransportControlsTimelineProperties timeline;
        const bool seekable = m_state.duration > 0 && !m_state.live;
        timeline.StartTime(toTimeSpan(0));
        timeline.MinSeekTime(toTimeSpan(0));
        timeline.EndTime(toTimeSpan(seekable ? m_state.duration : 0));
        timeline.MaxSeekTime(toTimeSpan(seekable ? m_state.duration : 0));
        timeline.Position(toTimeSpan(seekable ? std::min(m_state.position, m_state.duration) : 0));
        m_smtc.UpdateTimelineProperties(timeline);
    }

    std::shared_ptr<EventTarget> m_target;
    wm::Playback::MediaPlayer m_player{nullptr};
    wm::SystemMediaTransportControls m_smtc{nullptr};
    winrt::event_token m_buttonToken{};
    winrt::event_token m_seekToken{};
    core::MediaState m_state;
    QNetworkAccessManager* m_network = nullptr;
    QPointer<QNetworkReply> m_artworkReply;
    QString m_artworkUrl;
    QByteArray m_artwork;
    QElapsedTimer m_clock;
    bool m_registered = false;
    bool m_shown = false;
};

} // namespace

std::unique_ptr<MprisService> MprisService::create(const QString&, const QString&, QObject* parent)
{
    return std::make_unique<SmtcService>(parent);
}

} // namespace red::platform
