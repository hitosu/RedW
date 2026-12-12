// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: crash_handler on Windows (port/PORT.md, "Status and roadmap").
// Same contract as upstream's POSIX handler: a crash writes a short text report to the
// crash file (the exception, the faulting module + offset, the stack as module + offset),
// the next start reads it into lastCrashReport() for Diagnostics and bug reports, then
// removes it. A minidump goes next to it (<name>.dmp, replaced by the next crash), for
// a debugger. Unhandled SEH exceptions, abort() and CRT invalid-parameter / pure-call
// failures are caught. The handler uses only preallocated buffers and plain Win32
// calls; after writing, the exception goes on to Windows Error Reporting.

#include "platform/crash_handler.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <dbghelp.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cwchar>

namespace red::platform {

namespace {

wchar_t s_reportPath[MAX_PATH * 2] = {};
wchar_t s_dumpPath[MAX_PATH * 2] = {};
char s_dumpPathUtf8[MAX_PATH * 6] = {}; // for the report text, prepared at install
QString s_lastCrash;
volatile LONG s_handling = 0;

const char* exceptionName(DWORD code)
{
    switch (code) {
    case EXCEPTION_ACCESS_VIOLATION:
        return "EXCEPTION_ACCESS_VIOLATION";
    case EXCEPTION_STACK_OVERFLOW:
        return "EXCEPTION_STACK_OVERFLOW";
    case EXCEPTION_ILLEGAL_INSTRUCTION:
        return "EXCEPTION_ILLEGAL_INSTRUCTION";
    case EXCEPTION_INT_DIVIDE_BY_ZERO:
        return "EXCEPTION_INT_DIVIDE_BY_ZERO";
    case EXCEPTION_IN_PAGE_ERROR:
        return "EXCEPTION_IN_PAGE_ERROR";
    case EXCEPTION_PRIV_INSTRUCTION:
        return "EXCEPTION_PRIV_INSTRUCTION";
    case EXCEPTION_BREAKPOINT:
        return "EXCEPTION_BREAKPOINT";
    case 0xE06D7363:
        return "unhandled C++ exception";
    default:
        return "exception";
    }
}

void writeText(HANDLE file, const char* text)
{
    DWORD written = 0;
    WriteFile(file, text, static_cast<DWORD>(std::strlen(text)), &written, nullptr);
}

/// "Qt6Core.dll+0x1a2b3" for an address, without allocating.
void describeAddress(const void* address, char* out, size_t size)
{
    HMODULE module = nullptr;
    wchar_t path[MAX_PATH] = {};
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           static_cast<LPCWSTR>(address), &module) != FALSE &&
        GetModuleFileNameW(module, path, MAX_PATH) != 0) {
        const wchar_t* name = std::wcsrchr(path, L'\\');
        name = name != nullptr ? name + 1 : path;
        std::snprintf(out, size, "%ls+0x%llx", name,
                      static_cast<unsigned long long>(reinterpret_cast<const char*>(address) -
                                                      reinterpret_cast<const char*>(module)));
    } else {
        std::snprintf(out, size, "0x%p", address);
    }
}

/// The faulting thread's stack from the exception context (x64 unwind data; no
/// allocation, no dbghelp): frame 0 is the faulting instruction, not this handler.
unsigned unwind(const CONTEXT& start, void** frames, unsigned max)
{
    CONTEXT context = start;
    unsigned count = 0;
    while (count < max && context.Rip != 0) {
        frames[count++] = reinterpret_cast<void*>(context.Rip);
        DWORD64 imageBase = 0;
        PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(context.Rip, &imageBase, nullptr);
        if (function == nullptr) { // a leaf function: the return address is on top of the stack
            if (context.Rsp == 0 || IsBadReadPtr(reinterpret_cast<void*>(context.Rsp), sizeof(DWORD64))) {
                break;
            }
            context.Rip = *reinterpret_cast<DWORD64*>(context.Rsp);
            context.Rsp += sizeof(DWORD64);
            continue;
        }
        PVOID handlerData = nullptr;
        DWORD64 establisherFrame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, imageBase, context.Rip, function, &context, &handlerData,
                         &establisherFrame, nullptr);
    }
    return count;
}

void writeReport(EXCEPTION_POINTERS* info, const char* what)
{
    if (InterlockedExchange(&s_handling, 1) != 0 || s_reportPath[0] == L'\0') {
        return; // a crash inside the handler, or not installed
    }
    HANDLE file = CreateFileW(s_reportPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        char line[512];
        if (info != nullptr && info->ExceptionRecord != nullptr) {
            const EXCEPTION_RECORD* record = info->ExceptionRecord;
            char where[300];
            describeAddress(record->ExceptionAddress, where, sizeof where);
            std::snprintf(line, sizeof line, "crashed on %s (0x%08lX) at %s\n", exceptionName(record->ExceptionCode),
                          static_cast<unsigned long>(record->ExceptionCode), where);
            writeText(file, line);
            if (record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2) {
                std::snprintf(line, sizeof line, "  %s address 0x%llx\n",
                              record->ExceptionInformation[0] == 0   ? "reading"
                              : record->ExceptionInformation[0] == 1 ? "writing"
                                                                     : "executing",
                              static_cast<unsigned long long>(record->ExceptionInformation[1]));
                writeText(file, line);
            }
        } else {
            std::snprintf(line, sizeof line, "crashed on %s\n", what);
            writeText(file, line);
        }
        writeText(file, "\nstack (module+offset):\n");
        void* frames[62] = {};
        const unsigned count = info != nullptr && info->ContextRecord != nullptr
                                   ? unwind(*info->ContextRecord, frames, 62)
                                   : RtlCaptureStackBackTrace(0, 62, frames, nullptr);
        for (unsigned i = 0; i < count; ++i) {
            char where[300];
            describeAddress(frames[i], where, sizeof where);
            std::snprintf(line, sizeof line, "  #%02u %s\n", i, where);
            writeText(file, line);
        }
        HANDLE dump =
            CreateFileW(s_dumpPath, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (dump != INVALID_HANDLE_VALUE) {
            MINIDUMP_EXCEPTION_INFORMATION exception{GetCurrentThreadId(), info, FALSE};
            const BOOL ok = MiniDumpWriteDump(GetCurrentProcess(), GetCurrentProcessId(), dump,
                                              static_cast<MINIDUMP_TYPE>(MiniDumpWithThreadInfo |
                                                                         MiniDumpWithIndirectlyReferencedMemory),
                                              info != nullptr ? &exception : nullptr, nullptr, nullptr);
            CloseHandle(dump);
            writeText(file, "\nminidump: ");
            writeText(file, s_dumpPathUtf8);
            writeText(file, ok != FALSE ? "\n" : " (failed)\n");
        }
        CloseHandle(file);
    }
}

LONG WINAPI unhandledException(EXCEPTION_POINTERS* info)
{
    writeReport(info, "unhandled exception");
    return EXCEPTION_CONTINUE_SEARCH; // on to Windows Error Reporting, like the POSIX re-raise
}

extern "C" void onAbort(int)
{
    writeReport(nullptr, "abort()");
    std::signal(SIGABRT, SIG_DFL);
}

void onInvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned int, uintptr_t)
{
    writeReport(nullptr, "invalid parameter passed to a C runtime function");
    std::abort();
}

void onPureCall()
{
    writeReport(nullptr, "pure virtual function call");
    std::abort();
}

} // namespace

void installCrashHandler(const QString& crashFilePath)
{
    QFile previous(crashFilePath);
    if (previous.exists()) {
        if (previous.open(QIODevice::ReadOnly)) {
            s_lastCrash = QString::fromUtf8(previous.readAll());
            previous.close();
        }
        previous.remove();
    }
    const QFileInfo info(crashFilePath);
    const QString dump = info.absolutePath() + u'/' + info.completeBaseName() + QStringLiteral(".dmp");
    const std::wstring report = QFileInfo(crashFilePath).absoluteFilePath().toStdWString();
    const std::wstring dumpPath = dump.toStdWString();
    if (report.size() >= std::size(s_reportPath) || dumpPath.size() >= std::size(s_dumpPath)) {
        return;
    }
    wcsncpy_s(s_reportPath, report.c_str(), _TRUNCATE);
    wcsncpy_s(s_dumpPath, dumpPath.c_str(), _TRUNCATE);
    const QByteArray dumpUtf8 = QDir::toNativeSeparators(dump).toUtf8();
    strncpy_s(s_dumpPathUtf8, dumpUtf8.constData(), _TRUNCATE);
    // Room for the handler on the main thread after a stack overflow (the filter runs on
    // the overflowing thread).
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
    // Load dbghelp now: the handler must not be the first to load a DLL.
    LoadLibraryW(L"dbghelp.dll");
    SetUnhandledExceptionFilter(unhandledException);
    std::signal(SIGABRT, onAbort);
    _set_invalid_parameter_handler(onInvalidParameter);
    _set_purecall_handler(onPureCall);
}

QString lastCrashReport()
{
    return s_lastCrash;
}

} // namespace red::platform
