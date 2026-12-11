#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Port invariants. Run after every upstream merge and before every push.
#   1. No licensing-module file is in the tree or the index.
#   2. Nothing references the Ktechpit licence server.
#   3. Upstream files edited in place == port/upstream-edits.txt, each marked.
# Exit 0 = all good. See port/PORT.md.
set -uo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
cd "$(redw_root)"

fail=0
err() { echo "FAIL: $*"; fail=1; }

# 0: an unfinished merge is never "ok".
if unmerged=$(git diff --name-only --diff-filter=U) && [[ -n "$unmerged" ]]; then
    err "unresolved merge conflicts:"; echo "$unmerged"
fi

# 1
while IFS= read -r path; do
    if [[ -e "$path" ]] || [[ -n "$(git ls-files -- "$path")" ]]; then
        err "licensing module path present: $path (run port/scripts/strip-module.sh)"
    fi
done < <(redw_module_paths)

# 2: the licence endpoints (check, checkout, user portal; Red 9's RED/ paths).
# Not the "More apps" catalog (USS/public/api, product.php): MIT, allowed.
# Pattern split so this file does not match itself.
server='ktechpit\.com/''USS/(public/(check/|checkout|user/)|RED/)'
if hits=$(git grep -nIE "$server" -- src tests cmake CMakeLists.txt 2>/dev/null) && [[ -n "$hits" ]]; then
    err "licence server referenced:"; echo "$hits"
fi

# 3
if git rev-parse -q --verify MERGE_HEAD >/dev/null; then
    base=MERGE_HEAD           # mid-merge: compare with what is being merged
else
    base=$(git merge-base HEAD upstream/master)
fi
module_re=$(redw_module_paths | sed 's/[.]/\\./g' | paste -sd'|')
owned_re='^(port/|\.claude/|\.github/workflows/|\.gitattributes$|README\.md$)' # upstream workflows are stripped (lib.sh)
mapfile -t expected < <(grep -vE '^\s*(#|$)' port/upstream-edits.txt)
mapfile -t actual < <(git diff --name-only "$base" -- . \
    | grep -vE "$owned_re" | grep -vE "^($module_re)(/|$)" | sort -u)
for f in "${actual[@]}"; do
    printf '%s\n' "${expected[@]}" | grep -qxF -- "$f" \
        || err "upstream file edited but not in port/upstream-edits.txt: $f"
done
for f in "${expected[@]}"; do
    printf '%s\n' "${actual[@]}" | grep -qxF -- "$f" \
        || echo "note: listed in upstream-edits.txt but identical to upstream: $f"
    [[ -f "$f" ]] && ! grep -qE 'RedW-port|redw::' -- "$f" && err "no RedW-port marker in $f"
done

# 4: portable mode needs every app-data/cache path to go through redw::writableLocation
#    (port/src/redw/paths.h). New upstream calls must be switched over.
if hits=$(git grep -nE 'QStandardPaths::writableLocation\(QStandardPaths::(AppData|AppLocalData|Cache)Location' \
        -- src 2>/dev/null) && [[ -n "$hits" ]]; then
    err "use redw::writableLocation (portable mode) instead of:"; echo "$hits"
fi

# 5: Ktechpit references that are new since the port's review (info only: decide on each).
allowed='More apps from Ktechpit|ktechpit_apps|setOrganizationName.u"ktechpit"|com\.ktechpit\.red"_s|SPDX-FileCopyrightText|Keshav Bhatt|keshavbhatt/red|com\.ktechpit\.red\.png|RedW-port|Ktechpit licensing module|/com/ktechpit/red/track'
if hits=$(git grep -niE 'ktechpit|keshav' -- src tests 2>/dev/null | grep -viE "$allowed") && [[ -n "$hits" ]]; then
    echo "note: Ktechpit references (the port removes Ktechpit links and services):"; echo "$hits"
fi

if ((fail)); then echo "check: FAILED"; exit 1; fi
echo "check: ok (compared with $base)"
