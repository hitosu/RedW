// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: ScreenInhibitor on Windows (port/PORT.md, "Status and roadmap").
// A power request (PowerCreateRequest/PowerSetRequest) keeps the display on and the
// system awake while a video plays; it carries the reason, so `powercfg /requests` names
// RedW. If the request cannot be made, SetThreadExecutionState on the calling (GUI)
// thread does the same without a reason.

#include "platform/logging.h"
#include "platform/screen_inhibitor.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <string>

namespace red::platform {

namespace {

class PowerRequestInhibitor : public ScreenInhibitor
{
public:
    using ScreenInhibitor::ScreenInhibitor;
    ~PowerRequestInhibitor() override { release(); }

    void setInhibited(bool inhibited, const QString& reason) override
    {
        if (inhibited == m_inhibited) {
            return;
        }
        if (inhibited) {
            acquire(reason);
        } else {
            release();
        }
    }

    [[nodiscard]] bool isInhibited() const override { return m_inhibited; }

private:
    void acquire(const QString& reason)
    {
        std::wstring text = (reason.isEmpty() ? QStringLiteral("Playing video") : reason).toStdWString();
        REASON_CONTEXT context{};
        context.Version = POWER_REQUEST_CONTEXT_VERSION;
        context.Flags = POWER_REQUEST_CONTEXT_SIMPLE_STRING;
        context.Reason.SimpleReasonString = text.data();
        HANDLE request = PowerCreateRequest(&context);
        if (request != INVALID_HANDLE_VALUE && request != nullptr) {
            const bool display = PowerSetRequest(request, PowerRequestDisplayRequired) != FALSE;
            const bool system = PowerSetRequest(request, PowerRequestSystemRequired) != FALSE;
            if (display) {
                m_request = request;
                m_system = system;
                m_inhibited = true;
                qCDebug(lcPlatform) << "screen inhibit: power request set";
                return;
            }
            CloseHandle(request);
        }
        qCWarning(lcPlatform) << "screen inhibit: power request failed (" << GetLastError()
                              << "); using SetThreadExecutionState";
        if (SetThreadExecutionState(ES_CONTINUOUS | ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED) != 0) {
            m_executionState = true;
            m_inhibited = true;
        }
    }

    void release()
    {
        if (m_request != nullptr) {
            PowerClearRequest(m_request, PowerRequestDisplayRequired);
            if (m_system) {
                PowerClearRequest(m_request, PowerRequestSystemRequired);
            }
            CloseHandle(m_request);
            m_request = nullptr;
            m_system = false;
        }
        if (m_executionState) {
            SetThreadExecutionState(ES_CONTINUOUS);
            m_executionState = false;
        }
        if (m_inhibited) {
            qCDebug(lcPlatform) << "screen inhibit: released";
        }
        m_inhibited = false;
    }

    HANDLE m_request = nullptr;
    bool m_system = false;
    bool m_executionState = false;
    bool m_inhibited = false;
};

} // namespace

std::unique_ptr<ScreenInhibitor> ScreenInhibitor::create(QObject* parent)
{
    return std::make_unique<PowerRequestInhibitor>(parent);
}

} // namespace red::platform
