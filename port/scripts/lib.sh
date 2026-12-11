#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Shared helpers for the port scripts. Source it; do not run it.

redw_root() { git rev-parse --show-toplevel; }

# Paths of the Ktechpit licensing module, one per line, relative to the repo
# root. Read from upstream's REUSE.toml (the LicenseRef-Ktechpit-Licensing-Module
# annotation), so paths upstream adds to the module are picked up on the next
# merge; unioned with the paths known when the port was made, in case the
# REUSE.toml format changes.
redw_module_paths() {
    local root; root=$(redw_root)
    {
        if [[ -f "$root/REUSE.toml" ]]; then
            awk '
                /^\[\[annotations\]\]/ { paths = ""; inpath = 0; next }
                /^path[ \t]*=/ { inpath = 1; arr = ($0 ~ /=[ \t]*\[/) }
                inpath {
                    line = $0
                    while (match(line, /"[^"]+"/)) {
                        paths = paths substr(line, RSTART + 1, RLENGTH - 2) "\n"
                        line = substr(line, RSTART + RLENGTH)
                    }
                    if (!arr || $0 ~ /^[ \t]*\]/) inpath = 0
                    next
                }
                /SPDX-License-Identifier/ && /LicenseRef-Ktechpit-Licensing-Module/ { printf "%s", paths }
            ' "$root/REUSE.toml"
        fi
        cat <<'EOF'
src/modules/AccountAndLicense
src/core/licensing
src/services/licensing
src/ui/account_dialog.cpp
src/ui/account_dialog.h
src/ui/plans_dialog.cpp
src/ui/plans_dialog.h
tests/tst_daily_allowance.cpp
tests/tst_legacy_account.cpp
EOF
    } | sed -e 's#/\*\*$##' -e 's#/$##' | grep -v '^$' | sort -u
}
