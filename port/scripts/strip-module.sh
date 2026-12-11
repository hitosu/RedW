#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Removes the Ktechpit licensing module from the working tree and the index.
# Safe to run any time; during a merge it also resolves the modify/delete
# conflicts upstream changes to the module cause. See port/PORT.md.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
cd "$(redw_root)"

removed=0
while IFS= read -r path; do
    if [[ -e "$path" ]] || git ls-files --error-unmatch -- "$path" >/dev/null 2>&1; then
        git rm -r -q -f --ignore-unmatch -- "$path"
        rm -rf -- "$path"
        echo "removed: $path"
        removed=$((removed + 1))
    fi
done < <(redw_module_paths)
echo "strip-module: $removed path(s) removed"
