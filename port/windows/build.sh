#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Builds RedW for Windows from WSL with the Windows MSVC toolchain.
# MSVC and cmd.exe cannot work on \\wsl.localhost paths, so the tree is mirrored
# to a Windows drive first, then port/windows/build.cmd runs there.
#
#   port/windows/build.sh [configure|build|test|deploy|run|all|clean]   (default: build)
#
# Env: REDW_WIN_ROOT  mirror root, WSL path (default /mnt/c/dev/RedW)
#      REDW_QT        Qt kit, Windows path (default: newest C:\dev\Qt\6.*\msvc2022_64)
# Layout under the root: src\ (mirror), build\ (CMake/Ninja), deploy\ (windeployqt).
set -euo pipefail
repo=$(git -C "$(dirname "${BASH_SOURCE[0]}")" rev-parse --show-toplevel)
win_root=${REDW_WIN_ROOT:-/mnt/c/dev/RedW}

mkdir -p "$win_root/src"
rsync -a --delete --exclude=/.git --exclude='/build*/' --exclude=/out/ "$repo/" "$win_root/src/"

cmd=$(wslpath -w "$win_root/src/port/windows/build.cmd")
cd /mnt/c   # cmd.exe refuses a UNC working directory
export WSLENV=${WSLENV:+$WSLENV:}REDW_QT
exec cmd.exe /d /c "$cmd" "${1:-build}"
