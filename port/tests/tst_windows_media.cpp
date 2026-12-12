// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: the media controls backend (port/platform/windows/mpris_service_win.cpp).
// GUI test: it publishes a real media session, finds it the way the Windows media
// overlay does (GlobalSystemMediaTransportControlsSessionManager), checks what it shows,
// and presses Pause and Next through it.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Storage.Streams.h>

#include "platform/mpris_service.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QFile>
#include <QImage>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QtEnvironmentVariables>

#include <future>
#include <memory>
#include <optional>
#include <thread>

using namespace Qt::StringLiterals;
namespace wmc = winrt::Windows::Media::Control;

class TestWindowsMedia : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void sessionShowsAndControlsPlayback();
    void undecodableArtworkFallsBackToJpeg();
};

namespace {

struct Seen
{
    bool found = false;
    std::wstring artist;
    wmc::GlobalSystemMediaTransportControlsSessionPlaybackStatus status{};
    bool pauseEnabled = false;
    bool nextEnabled = false;
    double endSeconds = 0;
    quint64 thumbnailBytes = 0;
};

// Blocking WinRT calls (.get()) are not allowed on the GUI thread's single-threaded
// apartment, so every query runs on a worker thread while the GUI thread keeps
// delivering events.
// A call that never completes (a session without a media session manager) gives up after
// 15 s with an empty result instead of hanging the test; the worker is left behind.
template<typename F>
auto inWorker(F&& f) -> std::optional<decltype(f())>
{
    using Result = decltype(f());
    auto promise = std::make_shared<std::promise<Result>>();
    std::future<Result> future = promise->get_future();
    std::thread([promise, f = std::forward<F>(f)] {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        try {
            promise->set_value(f());
        } catch (...) {
            promise->set_exception(std::current_exception());
        }
    }).detach();
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    while (future.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
        if (std::chrono::steady_clock::now() > deadline) {
            return std::nullopt;
        }
        QCoreApplication::processEvents();
    }
    return future.get();
}

#define REQUIRE_WORKER(result)                                                                     \
    do {                                                                                           \
        if (!(result).has_value()) {                                                               \
            if (qEnvironmentVariableIsSet("CI")) {                                                 \
                QSKIP("the media session manager does not answer on this machine");              \
            }                                                                                      \
            QFAIL("the media session manager did not answer within 15 s");                         \
        }                                                                                          \
    } while (false)

std::optional<wmc::GlobalSystemMediaTransportControlsSession> findSession(const std::wstring& title)
{
    const auto manager = wmc::GlobalSystemMediaTransportControlsSessionManager::RequestAsync().get();
    for (const auto& session : manager.GetSessions()) {
        if (session.TryGetMediaPropertiesAsync().get().Title() == title) {
            return session;
        }
    }
    return std::nullopt;
}

} // namespace

void TestWindowsMedia::sessionShowsAndControlsPlayback()
{
    QStandardPaths::setTestModeEnabled(true); // lets the service read the local test picture
    auto service = red::platform::MprisService::create(u"Red"_s, u"red"_s);
    if (!service->isRegistered() && qEnvironmentVariableIsSet("CI")) {
        QSKIP("no media controls on this CI machine (Windows Server without Media Foundation)");
    }
    QVERIFY(service->isRegistered());
    QSignalSpy commands(service.get(), &red::platform::MprisService::commandRequested);

    const QString title = u"RedW media test %1"_s.arg(QCoreApplication::applicationPid());
    red::core::MediaState state;
    state.playback = red::core::MediaState::Playback::Playing;
    state.videoId = u"abcdefghijk"_s;
    state.title = title;
    state.artist = u"RedW channel"_s;
    state.duration = 120;
    state.position = 30;
    state.canGoNext = true;
    QTemporaryDir artDir;
    QVERIFY(artDir.isValid());
    QImage art(96, 54, QImage::Format_RGB32);
    art.fill(Qt::red);
    const QString artPath = artDir.filePath(u"art.png"_s);
    QVERIFY(art.save(artPath));
    state.artwork = QUrl::fromLocalFile(artPath).toString();
    service->setMediaState(state);

    const std::wstring wanted = title.toStdWString();
    Seen seen;
    // The thumbnail is downloaded after the rest shows: wait for both.
    for (int attempt = 0; attempt < 50 && (!seen.found || seen.thumbnailBytes == 0); ++attempt) {
        const auto result = inWorker([wanted] {
            Seen s;
            if (const auto session = findSession(wanted)) {
                s.found = true;
                s.artist = session->TryGetMediaPropertiesAsync().get().Artist().c_str();
                const auto info = session->GetPlaybackInfo();
                s.status = info.PlaybackStatus();
                s.pauseEnabled = info.Controls().IsPauseEnabled();
                s.nextEnabled = info.Controls().IsNextEnabled();
                s.endSeconds = std::chrono::duration<double>(session->GetTimelineProperties().EndTime()).count();
                if (const auto thumbnail = session->TryGetMediaPropertiesAsync().get().Thumbnail()) {
                    s.thumbnailBytes = thumbnail.OpenReadAsync().get().Size();
                }
            }
            return s;
        });
        REQUIRE_WORKER(result);
        seen = *result;
        if (!seen.found || seen.thumbnailBytes == 0) {
            QTest::qWait(200);
        }
    }
    if (!seen.found && qEnvironmentVariableIsSet("CI")) {
        QSKIP("the CI session has no media session manager");
    }
    QVERIFY2(seen.found, "no media session with the test title");
    QCOMPARE(QString::fromStdWString(seen.artist), u"RedW channel"_s);
    QVERIFY(seen.status == wmc::GlobalSystemMediaTransportControlsSessionPlaybackStatus::Playing);
    QVERIFY(seen.pauseEnabled);
    QVERIFY(seen.nextEnabled);
    QCOMPARE(qRound(seen.endSeconds), 120);
    QVERIFY2(seen.thumbnailBytes > 0, "the session has no thumbnail");

    const auto paused = inWorker([wanted] {
        const auto session = findSession(wanted);
        return session && session->TryPauseAsync().get();
    });
    REQUIRE_WORKER(paused);
    QVERIFY(*paused);
    QTRY_VERIFY_WITH_TIMEOUT(!commands.isEmpty(), 5000);
    QCOMPARE(commands.takeFirst().at(0).toString(), u"pause"_s);

    const auto skipped = inWorker([wanted] {
        const auto session = findSession(wanted);
        return session && session->TrySkipNextAsync().get();
    });
    REQUIRE_WORKER(skipped);
    QVERIFY(*skipped);
    QTRY_VERIFY_WITH_TIMEOUT(!commands.isEmpty(), 5000);
    QCOMPARE(commands.takeFirst().at(0).toString(), u"next"_s);

    // Nothing playing: the session goes away.
    service->setMediaState({});
    bool gone = false;
    for (int attempt = 0; attempt < 25 && !gone; ++attempt) {
        const auto result = inWorker([wanted] { return !findSession(wanted).has_value(); });
        REQUIRE_WORKER(result);
        gone = *result;
        if (!gone) {
            QTest::qWait(200);
        }
    }
    QVERIFY(gone);
}

// YouTube's artwork is WebP, which RedW cannot decode: the service fetches the video's
// JPEG thumbnail from i.ytimg.com instead (needs the network; REDW_TEST_OFFLINE skips).
void TestWindowsMedia::undecodableArtworkFallsBackToJpeg()
{
    if (qEnvironmentVariableIsSet("REDW_TEST_OFFLINE")) {
        QSKIP("REDW_TEST_OFFLINE is set");
    }
    QStandardPaths::setTestModeEnabled(true);
    auto service = red::platform::MprisService::create(u"Red"_s, u"red"_s);
    if (!service->isRegistered()) {
        QSKIP("no media controls here");
    }
    QTemporaryDir artDir;
    QVERIFY(artDir.isValid());
    const QString artPath = artDir.filePath(u"art.webp"_s);
    {
        QFile file(artPath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("RIFF\0\0\0\0WEBPVP8 not really a picture");
    }
    const QString title = u"RedW artwork test %1"_s.arg(QCoreApplication::applicationPid());
    red::core::MediaState state;
    state.playback = red::core::MediaState::Playback::Playing;
    state.videoId = u"jNQXAC9IVRw"_s; // "Me at the zoo": its thumbnail will not go away
    state.title = title;
    state.artist = u"RedW channel"_s;
    state.duration = 19;
    state.artwork = QUrl::fromLocalFile(artPath).toString();
    service->setMediaState(state);

    const std::wstring wanted = title.toStdWString();
    quint64 bytes = 0;
    for (int attempt = 0; attempt < 75 && bytes == 0; ++attempt) {
        const auto result = inWorker([wanted]() -> quint64 {
            if (const auto session = findSession(wanted)) {
                if (const auto thumbnail = session->TryGetMediaPropertiesAsync().get().Thumbnail()) {
                    return thumbnail.OpenReadAsync().get().Size();
                }
            }
            return 0;
        });
        REQUIRE_WORKER(result);
        bytes = *result;
        if (bytes == 0) {
            QTest::qWait(200);
        }
    }
    if (bytes == 0 && qEnvironmentVariableIsSet("CI")) {
        QSKIP("no thumbnail on CI (no network to i.ytimg.com?)");
    }
    QVERIFY2(bytes > 0, "the session got no thumbnail from the JPEG fallback");
}

QTEST_MAIN(TestWindowsMedia)
#include "tst_windows_media.moc"
