// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: TaskbarProgress on Windows (port/PORT.md, "Status and roadmap").
// The playback position as the green bar behind RedW's taskbar button (ITaskbarList3),
// when "Show the playback position as a progress bar on the taskbar" is on. The bar
// belongs to the main window; the interface hands us no window, so it is looked up
// among the visible top-level windows each time (cheap, and follows a re-created native
// window). After an Explorer restart the bar comes back with the next position change.

#include "platform/logging.h"
#include "platform/taskbar_progress.h"

#include <QGuiApplication>
#include <QWindow>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <shobjidl.h>

namespace red::platform {

namespace {

HWND mainWindowHandle()
{
    QWindow* fallback = nullptr;
    const auto windows = QGuiApplication::topLevelWindows();
    for (QWindow* w : windows) {
        if (!w->isVisible() || w->type() != Qt::Window || w->transientParent() != nullptr) {
            continue;
        }
        // Qt names a widget's native window after the widget's class.
        if (w->objectName() == QLatin1String("red::ui::MainWindowClassWindow")) {
            return reinterpret_cast<HWND>(w->winId());
        }
        if (fallback == nullptr) {
            fallback = w;
        }
    }
    return fallback != nullptr ? reinterpret_cast<HWND>(fallback->winId()) : nullptr;
}

class TaskbarListProgress : public TaskbarProgress
{
public:
    using TaskbarProgress::TaskbarProgress;

    ~TaskbarListProgress() override
    {
        clear();
        if (m_list != nullptr) {
            m_list->Release();
        }
    }

    void setProgress(double fraction) override
    {
        const HWND hwnd = mainWindowHandle();
        if (hwnd == nullptr || !ensureList()) {
            return;
        }
        const int permille = qBound(0, qRound(fraction * 1000), 1000);
        if (hwnd == m_hwnd && permille == m_permille) {
            return;
        }
        if (hwnd != m_hwnd && m_hwnd != nullptr) {
            m_list->SetProgressState(m_hwnd, TBPF_NOPROGRESS);
        }
        m_hwnd = hwnd;
        m_permille = permille;
        m_list->SetProgressState(hwnd, TBPF_NORMAL);
        m_list->SetProgressValue(hwnd, static_cast<ULONGLONG>(permille), 1000);
    }

    void clear() override
    {
        if (m_hwnd != nullptr && m_list != nullptr) {
            m_list->SetProgressState(m_hwnd, TBPF_NOPROGRESS);
        }
        m_hwnd = nullptr;
        m_permille = -1;
    }

private:
    bool ensureList()
    {
        if (m_list != nullptr) {
            return true;
        }
        if (m_failed) {
            return false;
        }
        HRESULT hr = CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&m_list));
        if (SUCCEEDED(hr)) {
            hr = m_list->HrInit();
        }
        if (FAILED(hr)) {
            qCWarning(lcPlatform) << "taskbar progress unavailable:" << Qt::hex << static_cast<quint32>(hr);
            if (m_list != nullptr) {
                m_list->Release();
                m_list = nullptr;
            }
            m_failed = true;
            return false;
        }
        return true;
    }

    ITaskbarList3* m_list = nullptr;
    HWND m_hwnd = nullptr;
    int m_permille = -1;
    bool m_failed = false;
};

} // namespace

std::unique_ptr<TaskbarProgress> TaskbarProgress::create(const QString&, QObject* parent)
{
    return std::make_unique<TaskbarListProgress>(parent);
}

} // namespace red::platform
