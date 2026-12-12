# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Windows-specific wiring, included by port_post.cmake. Upstream builds the
# no-op *_generic.cpp backends on every non-Linux OS; as each Windows backend
# lands in port/platform/windows/, add it to REDW_WIN_BACKENDS below and it
# replaces the generic stub of the same name.
#
#   backend name        upstream stub dropped              port source
#   screen_inhibitor    screen_inhibitor_generic.cpp       screen_inhibitor_win.cpp
#   ...

set(REDW_WIN_BACKENDS
    screen_inhibitor
    file_manager
    mpris_service
    taskbar_progress
    crash_handler
    gpu_stderr_watch
)
# Toast notifications: returned by createPlatformNotifier() (src/platform/notifier_factory.cpp).
target_sources(red_platform PRIVATE
    "${REDW_PORT_DIR}/platform/windows/toast_notifier.h"
    "${REDW_PORT_DIR}/platform/windows/toast_notifier.cpp")
# port/platform, not port/: port/VERSION would shadow <version> on a case-insensitive disk.
target_include_directories(red_platform PRIVATE "${REDW_PORT_DIR}/platform")
# Libraries the backends above need.
target_link_libraries(red_platform PRIVATE shell32 ole32 windowsapp dbghelp shcore shlwapi)
# The media controls download the thumbnail themselves (mpris_service_win.cpp).
find_package(Qt6 REQUIRED COMPONENTS Network)
target_link_libraries(red_platform PRIVATE Qt6::Network)

# Qt Test reads BLACKLIST from the test binary's directory: known Windows-only
# fixture failures (see the file for each reason).
if(RED_BUILD_TESTS)
    configure_file("${REDW_PORT_DIR}/tests/BLACKLIST" "${CMAKE_BINARY_DIR}/BLACKLIST" COPYONLY)
endif()

# The exe icon (red.ico is packed from upstream's PNGs by port/windows/make-ico.py).
target_sources(red PRIVATE "${REDW_PORT_DIR}/windows/red.rc")

# The version resource: <upstream version>-<port/VERSION>, e.g. 10.4.1-2 (10,4,1,2).
file(READ "${REDW_PORT_DIR}/VERSION" _redw_port_rev)
string(STRIP "${_redw_port_rev}" _redw_port_rev)
set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${REDW_PORT_DIR}/VERSION")
set(REDW_VERSION "${PROJECT_VERSION}-${_redw_port_rev}")
set(REDW_RC_VERSION "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},${_redw_port_rev}")
configure_file("${REDW_PORT_DIR}/windows/version.rc.in" "${CMAKE_BINARY_DIR}/redw_version.rc" @ONLY)
target_sources(red PRIVATE "${CMAKE_BINARY_DIR}/redw_version.rc")

foreach(_backend IN LISTS REDW_WIN_BACKENDS)
    redw_drop_sources(red_platform "(^|/)${_backend}_generic\\.cpp$")
    target_sources(red_platform PRIVATE
        "${REDW_PORT_DIR}/platform/windows/${_backend}_win.cpp")
endforeach()
