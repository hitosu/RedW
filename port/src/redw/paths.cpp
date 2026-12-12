// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later

#include "redw/paths.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

#include <iterator>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

using namespace Qt::StringLiterals;

namespace redw {

namespace {

// Works before QCoreApplication exists (preparePortable runs first in main).
QString exeDirectory()
{
#ifdef Q_OS_WIN
    wchar_t buffer[32768];
    const DWORD n = GetModuleFileNameW(nullptr, buffer, DWORD(std::size(buffer)));
    if (n == 0 || n >= std::size(buffer)) {
        return {};
    }
    return QFileInfo(QString::fromWCharArray(buffer, int(n))).absolutePath();
#else
    return {};
#endif
}

const QString& exeDir()
{
    static const QString dir = exeDirectory();
    return dir;
}

} // namespace

bool isPortable()
{
    static const bool portable = !exeDir().isEmpty() &&
                                 (QFileInfo::exists(exeDir() + u"/portable"_s) ||
                                  QFileInfo::exists(exeDir() + u"/portable.txt"_s));
    return portable;
}

QString portableDataRoot()
{
    return exeDir() + u"/data"_s;
}

QString writableLocation(QStandardPaths::StandardLocation type)
{
    if (isPortable()) {
        switch (type) {
        case QStandardPaths::AppDataLocation:
        case QStandardPaths::AppLocalDataLocation:
            return portableDataRoot() + u"/app"_s;
        case QStandardPaths::CacheLocation:
            return portableDataRoot() + u"/cache"_s;
        default:
            break;
        }
    }
    return QStandardPaths::writableLocation(type);
}

QString packageType()
{
    if (!exeDir().isEmpty() && QFileInfo::exists(exeDir() + u"/unins000.exe"_s)) {
        return u"RedW installer (per-user)"_s;
    }
    return isPortable() ? u"RedW portable"_s : u"native"_s;
}

void preparePortable()
{
    if (!isPortable()) {
        return;
    }
    QDir().mkpath(portableDataRoot() + u"/settings"_s);
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, portableDataRoot() + u"/settings"_s);
}

} // namespace redw
