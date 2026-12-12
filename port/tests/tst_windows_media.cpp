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

#include "platform/mpris_service.h"

#include <QCoreApplication>
#include <QSignalSpy>
#include <QTest>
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
    service->setMediaState(state);

    const std::wstring wanted = title.toStdWString();
    Seen seen;
    for (int attempt = 0; attempt < 50 && !seen.found; ++attempt) {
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
            }
            return s;
        });
        REQUIRE_WORKER(result);
        seen = *result;
        if (!seen.found) {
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

QTEST_MAIN(TestWindowsMedia)
#include "tst_windows_media.moc"
