// SPDX-FileCopyrightText: 2026 RedW contributors
// SPDX-License-Identifier: GPL-3.0-or-later
//
// RedW port: portable mode (port/PORT.md). Force-included into every red_* target
// by port/cmake/port_post.cmake, so upstream files call redw::writableLocation()
// without an #include edit.
//
// Portable mode is on when a file named "portable" or "portable.txt" sits next to
// red.exe. Then everything the app writes goes under <exe dir>\data:
//   data\app       AppDataLocation   (profile, engine, logs, downloads list, …)
//   data\cache     CacheLocation
//   data\settings  the settings INI (instead of the registry)
// Other locations (Downloads, Documents, …) are the user's, as usual.

#pragma once

#include <QStandardPaths>
#include <QString>

namespace redw {

/// The marker file is present next to the executable.
[[nodiscard]] bool isPortable();
/// <exe dir>/data (only meaningful when isPortable()).
[[nodiscard]] QString portableDataRoot();
/// QStandardPaths::writableLocation, redirected into the portable data folder.
[[nodiscard]] QString writableLocation(QStandardPaths::StandardLocation type);
/// Call first thing in main(), before any QSettings: sends settings to an INI file
/// in portable mode. A no-op otherwise.
void preparePortable();
/// How this copy was packaged, for Diagnostics and bug reports: "RedW installer
/// (per-user)" (the installer's uninstaller sits next to red.exe), "RedW portable", or
/// "native" (a build run from its build or deploy folder).
[[nodiscard]] QString packageType();

} // namespace redw
