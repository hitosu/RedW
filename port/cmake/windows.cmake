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
    # (none yet: the minimal port runs on the generic stubs)
)

# Qt Test reads BLACKLIST from the test binary's directory: known Windows-only
# fixture failures (see the file for each reason).
if(RED_BUILD_TESTS)
    configure_file("${REDW_PORT_DIR}/tests/BLACKLIST" "${CMAKE_BINARY_DIR}/BLACKLIST" COPYONLY)
endif()

# The exe icon (red.ico is packed from upstream's PNGs by port/windows/make-ico.py).
target_sources(red PRIVATE "${REDW_PORT_DIR}/windows/red.rc")

foreach(_backend IN LISTS REDW_WIN_BACKENDS)
    redw_drop_sources(red_platform "(^|/)${_backend}_generic\\.cpp$")
    target_sources(red_platform PRIVATE
        "${REDW_PORT_DIR}/platform/windows/${_backend}_win.cpp")
endforeach()
