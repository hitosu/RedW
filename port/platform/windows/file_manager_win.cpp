// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: file_manager on Windows (port/PORT.md, "Status and roadmap").
// "Show in folder" opens Explorer with the file selected (SHOpenFolderAndSelectItems);
// the rest goes through QDesktopServices like upstream's generic backend. Only web and
// mail links are handed to Windows: any other registered scheme (search-ms:, ms-*:,
// custom protocol handlers) would otherwise launch from a page link.

#include "platform/file_manager.h"
#include "platform/logging.h"

#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QUrl>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <objbase.h>
#include <shlobj.h>

namespace red::platform {

namespace {

bool selectInExplorer(const QString& filePath)
{
    const std::wstring native = QDir::toNativeSeparators(QFileInfo(filePath).absoluteFilePath()).toStdWString();
    // Qt's GUI thread is already in an apartment; a worker thread gets its own here.
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    PIDLIST_ABSOLUTE item = ILCreateFromPathW(native.c_str());
    bool ok = false;
    if (item != nullptr) {
        const HRESULT hr = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
        ok = SUCCEEDED(hr);
        if (!ok) {
            qCWarning(lcPlatform) << "SHOpenFolderAndSelectItems failed" << Qt::hex << static_cast<quint32>(hr);
        }
        ILFree(item);
    }
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
    return ok;
}

} // namespace

bool openDirectory(const QString& directory)
{
    return QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
}

bool revealInFileManager(const QString& filePath)
{
    const QFileInfo info(filePath);
    if (info.exists() && selectInExplorer(filePath)) {
        return true;
    }
    return openDirectory(info.absolutePath());
}

bool openFile(const QString& filePath)
{
    return QDesktopServices::openUrl(QUrl::fromLocalFile(filePath));
}

bool openUrl(const QString& url)
{
    const QUrl target(url);
    const QString scheme = target.scheme().toLower();
    if (scheme != QLatin1String("http") && scheme != QLatin1String("https") &&
        scheme != QLatin1String("mailto")) {
        qCWarning(lcPlatform) << "not opening a" << scheme << "link";
        return false;
    }
    return QDesktopServices::openUrl(target);
}

} // namespace red::platform
