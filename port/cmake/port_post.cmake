# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# RedW port, part 2: included from the top-level CMakeLists.txt right AFTER
# add_subdirectory(src). It rewires upstream's targets from outside, so that the
# upstream CMakeLists files stay (almost) untouched and merge cleanly:
#   - drops the licensing module's sources and adds the shims in port/shim/;
#   - on Windows, swaps the generic platform stubs for port/platform/windows/.
# See port/PORT.md.

set(REDW_PORT_DIR "${CMAKE_CURRENT_LIST_DIR}/..")
cmake_path(NORMAL_PATH REDW_PORT_DIR)

# Removes from target's SOURCES every entry matching regex.
function(redw_drop_sources target regex)
    get_target_property(_srcs ${target} SOURCES)
    set(_kept "")
    set(_dropped "")
    foreach(_src IN LISTS _srcs)
        if(_src MATCHES "${regex}")
            list(APPEND _dropped "${_src}")
        else()
            list(APPEND _kept "${_src}")
        endif()
    endforeach()
    set_property(TARGET ${target} PROPERTY SOURCES "${_kept}")
    if(_dropped)
        message(STATUS "RedW: ${target}: dropped ${_dropped}")
    endif()
endfunction()

# --- Licensing module -> shims ------------------------------------------------
redw_drop_sources(red_core "(^|/)licensing/")
redw_drop_sources(red_services "(^|/)licensing/")
redw_drop_sources(red_ui "(^|/)(account|plans)_dialog\\.(cpp|h)$")

# The shims sit at the include paths the GPL code already uses
# ("services/licensing/license_service.h", ...), so no #include changes.
target_include_directories(red_core BEFORE PUBLIC "${REDW_PORT_DIR}/shim")
target_sources(red_core PRIVATE
    "${REDW_PORT_DIR}/shim/core/licensing/daily_allowance.h")
target_sources(red_services PRIVATE
    "${REDW_PORT_DIR}/shim/services/licensing/license_service.h"
    "${REDW_PORT_DIR}/shim/services/licensing/license_service.cpp")
target_sources(red_ui PRIVATE
    "${REDW_PORT_DIR}/shim/ui/account_dialog.h"
    "${REDW_PORT_DIR}/shim/ui/account_dialog.cpp")

# --- Windows ------------------------------------------------------------------
if(WIN32)
    include("${CMAKE_CURRENT_LIST_DIR}/windows.cmake")
endif()
