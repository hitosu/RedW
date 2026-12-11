---
name: sync-upstream
description: Use when the user asks to update, sync or merge RedW from upstream Red (keshavbhatt/red), pull a new Red release into the port, or check the port after an upstream change.
---

# Sync RedW with upstream Red

Read `port/PORT.md` first: it holds the rules this procedure relies on.

1. **Start clean.** `git status` must be clean on `master`. If not, stop and ask.
2. **Merge without committing:** run `port/scripts/sync-upstream.sh` (optionally with a tag,
   e.g. `v10.5.0`). It fetches, prints the incoming commits and the hot-spot diff, merges with
   `--no-commit`, re-strips the licensing module and upstream's Linux workflows (`.github/workflows/*` except `redw-*`), lists conflicts and runs `check.sh`.
3. **Read the hot-spot report** before resolving anything:
   - changed `src/platform/*.h` interface → the Windows backend in `port/platform/windows/`
     must follow it;
   - new platform interface or new `Q_OS_LINUX`/`QDBus` code → note a Windows twin is needed
     (add a row to the roadmap table in `port/PORT.md`), and implement it if it is small;
   - new or changed licensing UI or calls (`LicenseService`, `AccountDialog`, `PlansDialog`,
     Pro/evaluation prompts, download limits) → remove them, as the port already did (see
     `port/upstream-edits.txt`); RedW has no paid tier and no accounts;
   - changed upstream `README.md` → RedW's README is kept by the merge; copy upstream's new
     *Features* section into it (no Linux store links, no licensing text);
   - changed `REUSE.toml`/`LICENSING.md` → re-read the licensing rules; tell the user what
     changed. Never keep, restore or call the licensing module.
4. **Resolve conflicts:** take upstream's side, then re-apply the port's one-line
   `RedW-port` edits. Keep `port/upstream-edits.txt` in sync. Then `git add -A`.
5. **Verify:** `port/windows/build.sh all` (build, unit tests, deploy) must pass, and
   `port/scripts/check.sh` must print `check: ok`. Fix failures; for a failure that also
   exists in upstream itself, say so instead of patching around it.
6. **Report and stop:** summarise incoming upstream changes, conflicts and how they were
   resolved, port changes made, test results. Commit (`Merge upstream <version>`) and push to
   `origin master` only if the user asked for it in this turn. Never push tags.
