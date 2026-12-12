# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# RedW port, part 2: included from the top-level CMakeLists.txt right AFTER
# add_subdirectory(src). It rewires upstream's targets from outside, so that the
# upstream CMakeLists files stay (almost) untouched and merge cleanly:
#   - drops the licensing module's sources and adds the shim in port/shim/;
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

# The UI's licensing calls are removed in place (port/upstream-edits.txt).
# What remains is core::Settings storing upstream's DailyAllowance value type
# (a non-UI leftover); the shim provides that type at the same include path.
target_include_directories(red_core BEFORE PUBLIC "${REDW_PORT_DIR}/shim")
target_sources(red_core PRIVATE
    "${REDW_PORT_DIR}/shim/core/licensing/daily_allowance.h")

# --- Portable mode (port/src/redw/paths.h) -------------------------------------
# Force-included everywhere, so upstream call sites use redw::writableLocation()
# without an #include edit.
target_sources(red_core PRIVATE
    "${REDW_PORT_DIR}/src/redw/paths.h"
    "${REDW_PORT_DIR}/src/redw/paths.cpp"
    "${REDW_PORT_DIR}/src/redw/graphics_adapter.h"
    "${REDW_PORT_DIR}/src/redw/graphics_adapter.cpp")
if(WIN32)
    target_link_libraries(red_core PRIVATE dxgi)
endif()
target_include_directories(red_core PUBLIC "${REDW_PORT_DIR}/src")
if(MSVC)
    target_compile_options(red_core PUBLIC "/FIredw/paths.h")
else()
    target_compile_options(red_core PUBLIC -include redw/paths.h)
endif()

# --- Update components (port/src/redw/component_updater.h) ---------------------
# The overflow menu's "Update components…": logic in red_services, dialog in red_ui;
# src/ui/main_window.cpp adds the entry with one call (port/upstream-edits.txt).
target_sources(red_services PRIVATE
    "${REDW_PORT_DIR}/src/redw/component_updater.h"
    "${REDW_PORT_DIR}/src/redw/component_updater.cpp")
target_sources(red_ui PRIVATE
    "${REDW_PORT_DIR}/src/redw/update_components_dialog.h"
    "${REDW_PORT_DIR}/src/redw/update_components_dialog.cpp")

# --- Watch list (port/src/redw/watch_list.h) -----------------------------------
# The list in red_web (the link menu and Shift+click hook in there), its rail panel in red_ui.
target_sources(red_web PRIVATE
    "${REDW_PORT_DIR}/src/redw/watch_list.h"
    "${REDW_PORT_DIR}/src/redw/watch_list.cpp")
target_sources(red_ui PRIVATE
    "${REDW_PORT_DIR}/src/redw/watch_list_panel.h"
    "${REDW_PORT_DIR}/src/redw/watch_list_panel.cpp"
    "${REDW_PORT_DIR}/src/redw/open_link_bar.h"
    "${REDW_PORT_DIR}/src/redw/open_link_bar.cpp")

# --- Encrypted cookie store (port/src/redw/secure_cookies.h) --------------------
# src/web/web_profile.cpp switches the profile to it with two marked lines.
target_sources(red_web PRIVATE
    "${REDW_PORT_DIR}/src/redw/secure_cookies.h"
    "${REDW_PORT_DIR}/src/redw/secure_cookies.cpp")
if(WIN32)
    target_link_libraries(red_web PRIVATE crypt32)
endif()

# The port's own unit tests. tests/ is added after this file, so the test is
# defined at the end of the top-level directory, with red_add_test (tests/CMakeLists.txt).
function(redw_add_port_tests)
    if(RED_BUILD_TESTS AND COMMAND red_add_test)
        find_package(Qt6 REQUIRED COMPONENTS Test) # imported targets are per directory
        red_add_test(tst_component_updater "${REDW_PORT_DIR}/tests/tst_component_updater.cpp" red_services)
        set_tests_properties(tst_component_updater PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        red_add_test(tst_secure_cookies "${REDW_PORT_DIR}/tests/tst_secure_cookies.cpp" red_web)
        set_tests_properties(tst_secure_cookies PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        red_add_test(tst_open_link "${REDW_PORT_DIR}/tests/tst_open_link.cpp" red_ui)
        set_tests_properties(tst_open_link PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        red_add_test(tst_watch_list "${REDW_PORT_DIR}/tests/tst_watch_list.cpp" red_web)
        set_tests_properties(tst_watch_list PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
        red_add_test(tst_secure_cookie_store "${REDW_PORT_DIR}/tests/tst_secure_cookie_store.cpp" red_web GUI)
        if(WIN32)
            red_add_test(tst_windows_platform "${REDW_PORT_DIR}/tests/tst_windows_platform.cpp" red_platform)
            target_link_libraries(tst_windows_platform PRIVATE powrprof)
            red_add_test(tst_windows_reveal "${REDW_PORT_DIR}/tests/tst_windows_reveal.cpp" red_platform GUI)
            red_add_test(tst_windows_media "${REDW_PORT_DIR}/tests/tst_windows_media.cpp" red_platform GUI)
            target_link_libraries(tst_windows_media PRIVATE windowsapp)
            red_add_test(tst_windows_taskbar "${REDW_PORT_DIR}/tests/tst_windows_taskbar.cpp" red_platform GUI)
            red_add_test(tst_windows_gpu_watch "${REDW_PORT_DIR}/tests/tst_windows_gpu_watch.cpp" red_platform)
            red_add_test(tst_windows_crash "${REDW_PORT_DIR}/tests/tst_windows_crash.cpp" red_platform)
            red_add_test(tst_windows_toast "${REDW_PORT_DIR}/tests/tst_windows_toast.cpp" red_platform GUI)
            target_include_directories(tst_windows_toast PRIVATE "${REDW_PORT_DIR}/platform")
            target_link_libraries(tst_windows_toast PRIVATE windowsapp)
        endif()
    endif()
endfunction()
cmake_language(DEFER DIRECTORY "${CMAKE_SOURCE_DIR}" CALL redw_add_port_tests)

# --- Windows ------------------------------------------------------------------
if(WIN32)
    include("${CMAKE_CURRENT_LIST_DIR}/windows.cmake")
endif()
