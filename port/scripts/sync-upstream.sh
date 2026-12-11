#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
#
# Merges upstream into the current branch WITHOUT committing, re-strips the
# licensing module, and prints what needs a human (or AI) look. The commit is
# left to you. Usage: port/scripts/sync-upstream.sh [ref]   (default upstream/master)
# See port/PORT.md, "Updating from upstream".
set -euo pipefail
here=$(dirname "${BASH_SOURCE[0]}")
source "$here/lib.sh"
cd "$(redw_root)"

ref=${1:-upstream/master}
[[ -z "$(git status --porcelain)" ]] || { echo "working tree not clean; commit or stash first" >&2; exit 1; }

git fetch upstream --tags
before=$(git rev-parse HEAD)
base=$(git merge-base HEAD "$ref")
count=$(git rev-list --count "$base..$ref")
if [[ "$count" == 0 ]]; then echo "already up to date with $ref"; exit 0; fi

echo "== $count upstream commit(s) to merge:"
git log --oneline --no-decorate "$base..$ref"

echo; echo "== upstream changes in port hot spots (review these against the port):"
git diff --stat "$base" "$ref" -- \
    'CMakeLists.txt' '**/CMakeLists.txt' 'cmake/' \
    'src/platform/' 'src/main.cpp' 'src/app/' \
    'src/ui/main_window.*' 'src/ui/downloads_hub.*' 'src/ui/actions.*' 'src/ui/about_dialog.*' \
    'src/core/settings/' 'REUSE.toml' 'LICENSING.md' '.github/' \
    'README.md' || true   # README.md: ours is kept; refresh its Features from upstream's by hand

echo; echo "== new Linux-only code upstream (may need a Windows twin):"
git diff "$base" "$ref" -- src | grep -nE '^\+.*(Q_OS_LINUX|Q_OS_UNIX|if\(LINUX\)|QDBus|unistd\.h)' || echo "(none)"

echo; echo "== merging $ref (no commit)"
git config merge.ours.driver true   # .gitattributes: README.md merge=ours
set +e
git merge --no-ff --no-commit "$ref"
set -e

echo; echo "== re-stripping the licensing module"
"$here/strip-module.sh"

conflicts=$(git diff --name-only --diff-filter=U)
echo
if [[ -n "$conflicts" ]]; then
    echo "== CONFLICTS to resolve (keep the RedW-port edits, take upstream otherwise):"
    echo "$conflicts"
else
    echo "== no conflicts left"
fi

echo; echo "== port check"
"$here/check.sh" || true

cat <<EOF

Next:
  1. resolve conflicts (if any), then: git add -A
  2. build and test:  port/windows/build.sh all
  3. port/scripts/check.sh  must print "check: ok"
  4. commit the merge (message: "Merge upstream <version>"), push
  To abandon: git merge --abort   (HEAD was $before)
EOF
