# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# RedW port, part 1: included from the top-level CMakeLists.txt right BEFORE
# add_subdirectory(src). See port/PORT.md.

# The licensing module must not be in the tree (LICENSING.md). After an upstream
# merge, port/scripts/strip-module.sh removes it again.
foreach(_redw_path
        src/modules/AccountAndLicense
        src/core/licensing
        src/services/licensing
        src/ui/account_dialog.cpp
        src/ui/plans_dialog.cpp
        src/modules/KtechpitApps)
    if(EXISTS "${PROJECT_SOURCE_DIR}/${_redw_path}")
        message(FATAL_ERROR
            "RedW: '${_redw_path}' is Ktechpit code the port removes (licensing module or "
            "app catalog). Run port/scripts/strip-module.sh.")
    endif()
endforeach()

# src/services links 'account_license' by name; the port's empty stand-in.
add_library(account_license INTERFACE)
# src/ui links 'ktechpit_apps' (the "More apps" catalog, removed) by name.
add_library(ktechpit_apps INTERFACE)

# Upstream only includes GNUInstallDirs on Linux, but install(TARGETS red ...)
# uses CMAKE_INSTALL_BINDIR everywhere.
include(GNUInstallDirs)
