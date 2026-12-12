// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: GpuStderrWatch on Windows (port/PORT.md, "Status and roadmap").
// Same idea as upstream's Linux watch: stderr goes through a pipe that is scanned for
// Chromium's GPU context-loss lines ("context is marked as lost", "Failed to create
// SharedImageStub" also come from the D3D/ANGLE path) and forwarded unchanged to the
// original stderr, if the process had one (a GUI exe started from Explorer has none).
// Both the C runtime's fd 2 and the Win32 STD_ERROR_HANDLE point at the pipe, so
// child processes that inherit standard handles (the web engine's) write into it too.
// Windows pipes do not work with QSocketNotifier: a reader thread blocks on the pipe
// and posts the bytes to the GUI thread, where onReadable() splits and scans lines.

#include "platform/gpu_stderr_watch.h"
#include "platform/logging.h"

#include <QDateTime>
#include <QMetaObject>
#include <QPointer>
#include <QThread>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>

#include <atomic>

namespace red::platform {

namespace {
// One watch per process (main.cpp makes one); the header has no room for these.
HANDLE s_originalStdErr = nullptr;
QThread* s_reader = nullptr;
std::atomic<DWORD> s_readerThreadId{0};
std::atomic<bool> s_stopping{false};
} // namespace

GpuStderrWatch::GpuStderrWatch(QObject* parent)
    : QObject(parent)
{}

GpuStderrWatch::~GpuStderrWatch()
{
    if (s_reader == nullptr) {
        return;
    }
    // Put fd 2 and the std handle back first (this drops our copy of the write end), then
    // stop the reader. Web engine processes may still hold the write end, so the reader's
    // blocking read is cancelled rather than waited out; a cancel that lands between two
    // reads is repeated. The saved stderr and the read end are closed only once the
    // reader is gone (it writes to the one and reads the other); if it never stops, both
    // are left open for the exiting process.
    if (m_savedStderr >= 0) {
        _dup2(m_savedStderr, 2);
    } else {
        _close(2);
    }
    SetStdHandle(STD_ERROR_HANDLE, s_originalStdErr);
    s_stopping = true;
    bool stopped = false;
    for (int attempt = 0; attempt < 20 && !stopped; ++attempt) {
        if (const DWORD id = s_readerThreadId.load(); id != 0) {
            if (HANDLE thread = OpenThread(THREAD_TERMINATE, FALSE, id); thread != nullptr) {
                CancelSynchronousIo(thread);
                CloseHandle(thread);
            }
        }
        stopped = s_reader->wait(100);
    }
    if (!stopped) {
        s_reader = nullptr; // leaked with its fds: the process is on its way out
        return;
    }
    delete s_reader;
    s_reader = nullptr;
    if (m_savedStderr >= 0) {
        _close(m_savedStderr);
        m_savedStderr = -1;
    }
    if (m_readFd >= 0) {
        _close(m_readFd);
        m_readFd = -1;
    }
}

bool GpuStderrWatch::install()
{
    if (s_reader != nullptr) {
        return false;
    }
    s_stopping = false;
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE readEnd = nullptr;
    HANDLE writeEnd = nullptr;
    if (CreatePipe(&readEnd, &writeEnd, &inherit, 64 * 1024) == FALSE) {
        return false;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0); // only the write end goes to children
    const int readFd = _open_osfhandle(reinterpret_cast<intptr_t>(readEnd), _O_RDONLY | _O_BINARY);
    const int writeFd = _open_osfhandle(reinterpret_cast<intptr_t>(writeEnd), _O_WRONLY | _O_BINARY);
    if (readFd < 0 || writeFd < 0) {
        if (readFd >= 0) {
            _close(readFd);
        } else {
            CloseHandle(readEnd);
        }
        if (writeFd >= 0) {
            _close(writeFd);
        } else {
            CloseHandle(writeEnd);
        }
        return false;
    }
    s_originalStdErr = GetStdHandle(STD_ERROR_HANDLE);
    m_savedStderr = _fileno(stderr) >= 0 ? _dup(2) : -1; // -1: a GUI process without stderr
    if (_dup2(writeFd, 2) != 0) {
        _close(readFd);
        _close(writeFd);
        if (m_savedStderr >= 0) {
            _close(m_savedStderr);
            m_savedStderr = -1;
        }
        return false;
    }
    _close(writeFd);
    // fd 2's own handle (an inheritable duplicate) is what children get.
    SetStdHandle(STD_ERROR_HANDLE, reinterpret_cast<HANDLE>(_get_osfhandle(2)));
    SetHandleInformation(reinterpret_cast<HANDLE>(_get_osfhandle(2)), HANDLE_FLAG_INHERIT, HANDLE_FLAG_INHERIT);
    m_readFd = readFd;

    const int saved = m_savedStderr;
    QPointer<GpuStderrWatch> self(this);
    s_reader = QThread::create([readFd, saved, self] {
        s_readerThreadId = GetCurrentThreadId();
        char chunk[4096];
        while (!s_stopping) {
            const int n = _read(readFd, chunk, sizeof chunk);
            if (n <= 0 || s_stopping) {
                break;
            }
            if (saved >= 0) {
                _write(saved, chunk, static_cast<unsigned>(n)); // unchanged pass-through
            }
            const QByteArray bytes(chunk, n);
            QMetaObject::invokeMethod(
                self.data(),
                [self, bytes] {
                    if (!self.isNull()) {
                        static int logged = 0;
                        if (logged < 5 && !bytes.contains("stderr watch")) { // what reaches the pipe
                            ++logged;
                            qCDebug(lcPlatform) << "stderr watch:" << bytes.left(160);
                        }
                        self->m_buffer.append(bytes);
                        self->onReadable();
                    }
                },
                Qt::QueuedConnection);
        }
        s_readerThreadId = 0;
    });
    s_reader->setObjectName(QStringLiteral("redw-stderr-watch"));
    s_reader->start();
    return true;
}

void GpuStderrWatch::onReadable()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    qsizetype nl = 0;
    while ((nl = m_buffer.indexOf('\n')) >= 0) {
        QString line = QString::fromUtf8(m_buffer.constData(), nl);
        if (line.endsWith(u'\r')) {
            line.chop(1);
        }
        m_buffer.remove(0, nl + 1);
        if (m_detector.observe(now, line)) {
            Q_EMIT gpuContextLostStorm();
        }
    }
    if (m_buffer.size() > 65536) {
        m_buffer.clear(); // a single runaway line without a newline: do not grow
    }
}

} // namespace red::platform
