# RedW — the Windows port of Red

RedW is a fork of [Red](https://github.com/keshavbhatt/red) (Keshav Bhatt / Ktechpit) that
builds and runs on Windows. It tracks upstream `master` by regular merges. Everything in
this file is about keeping those merges cheap.

## Remotes and branches

| remote     | URL                                       | role                       |
|------------|-------------------------------------------|----------------------------|
| `upstream` | https://github.com/keshavbhatt/red         | read-only; never push      |
| `origin`   | git@github.com:hitosu/RedW.git            | the port                   |

`master` = upstream `master` + port commits + merge commits. Never rebase it (merges keep
upstream's history intact, so `git merge-base` always finds the last synced upstream commit).
Do not push upstream's `v*` tags to `origin`: they trigger upstream's release workflows.

## The rules

1. **Port code lives under `port/`** (and port-owned workflows are `.github/workflows/redw-*.yml`).
   Upstream files are edited in place only when there is no way to hook in from outside.
2. **Every in-place edit** is as small as possible (one line is ideal), carries a `RedW-port`
   comment, and its file is listed in `port/upstream-edits.txt`. `port/scripts/check.sh`
   enforces both.
3. **The Ktechpit licensing module is never in this tree** (see "Licensing" below).
   `port/scripts/strip-module.sh` removes it; `check.sh` and the CMake configure step fail
   if it is back.
4. **Windows backends implement upstream's existing interfaces** in `src/platform/*.h`
   (`MprisService`, `ScreenInhibitor`, `TaskbarProgress`, …) from `port/platform/windows/`;
   never change the interface headers. Upstream's own design already selects backends per OS
   in CMake; `port/cmake/windows.cmake` does the selection for Windows.
5. Fixes that are not Windows-specific (a bug, a portability fix in shared code) are better
   sent upstream as a PR than kept here: every kept edit is a future merge conflict.

## How the port hooks in

* `CMakeLists.txt` includes `port/cmake/port_pre.cmake` before `add_subdirectory(src)` and
  `port/cmake/port_post.cmake` after it.
* `port_pre.cmake`: fails if the module is present, defines an empty `account_license`
  target (upstream's `red_services` links it by name), includes `GNUInstallDirs` on all OSes.
* `port_post.cmake`: removes the module's sources from `red_core`, `red_services`, `red_ui`
  (by regex on the target's `SOURCES`, so upstream's lists stay untouched), adds the shims,
  and on Windows includes `windows.cmake`.
* `port/shim/` holds replacements at the **same include paths** as the removed module files
  (`services/licensing/license_service.h`, `core/licensing/daily_allowance.h`,
  `ui/account_dialog.h`), so no upstream `#include` or call site changes. They declare only
  what GPL code calls, with "everything allowed" answers. If upstream starts calling a new
  member, the build breaks there: add it to the shim.
* `port/windows/build.sh` (WSL) / `build.cmd` (native) build, test, and package.

## Licensing

Red is GPL-3.0-or-later **except** its account/licence/allowance module, which is under the
*Ktechpit Licensing Module License* (`LICENSING.md`, `REUSE.toml`). That licence forbids
modifying, bypassing or redistributing the module, and `LICENSING.md` requires a fork that
ships builds to **leave the module out, replace what it provides, and never contact
Ktechpit's licence servers**. The port does exactly that: the module is deleted, and the shims
are the port's own GPL code. The paths are read from upstream's `REUSE.toml`, so if upstream
moves the module into new files, `strip-module.sh` follows.

Note: upstream's git *history* still contains the module (it is how merges work). Keep
`origin` private, or re-check this with the licence text before making it public.

The "More apps from Ktechpit" strip (`src/modules/KtechpitApps`, MIT) stays; it is allowed.

## Updating from upstream

Use the `sync-upstream` project skill (`.claude/skills/sync-upstream/SKILL.md`), or by hand:

```sh
port/scripts/sync-upstream.sh          # fetch, merge --no-commit, strip module, report
# resolve conflicts if any (keep RedW-port edits, take upstream otherwise), git add -A
port/windows/build.sh all              # build + unit tests + deploy
port/scripts/check.sh                  # must print "check: ok"
git commit                             # "Merge upstream vX.Y.Z"
git push origin master
```

`sync-upstream.sh` prints, before merging, the upstream changes in the port's hot spots
(CMake files, `src/platform/`, the shimmed call sites, `REUSE.toml`/`LICENSING.md`) and any
new Linux-only code (`Q_OS_LINUX`, `QDBus`, …). Those are what need a look: a new platform
interface needs a Windows backend; a new Linux-only feature may need a Windows twin.

## Building on Windows

Prerequisites (Windows side): Visual Studio 2022 Build Tools with "Desktop development with
C++" (gives MSVC, CMake, Ninja, the Windows SDK), and Qt 6.11+ `msvc2022_64` with the
`qtwebengine`, `qtwebchannel`, `qtpositioning` modules under `C:\Qt` (or `REDW_QT`).

```sh
port/windows/build.sh            # build (configures on first run)
port/windows/build.sh test       # + unit tests
port/windows/build.sh deploy     # + windeployqt into C:\dev\RedW\deploy
port/windows/build.sh run        # + start it
port/windows/build.sh all        # build, test, deploy
```

The source is mirrored to `C:\dev\RedW\src` (MSVC cannot use `\\wsl.localhost` paths);
edit in WSL, never in the mirror. CI: `.github/workflows/redw-windows.yml`.

## Status and roadmap

Phase 1 (minimal): builds on Windows with upstream's generic (no-op) platform stubs.

Phase 2 (full functions), one backend per file in `port/platform/windows/`, each added to
`REDW_WIN_BACKENDS` in `port/cmake/windows.cmake`:

| upstream interface (Linux backend)                 | Windows backend                                   | status  |
|----------------------------------------------------|---------------------------------------------------|---------|
| `ScreenInhibitor` (D-Bus)                           | `SetThreadExecutionState`                          | todo    |
| `TaskbarProgress` (Unity launcher D-Bus)            | `ITaskbarList3`                                    | todo    |
| `MprisService` (MPRIS D-Bus)                        | System Media Transport Controls (WinRT)           | todo    |
| `file_manager` (xdg portal)                         | `SHOpenFolderAndSelectItems`, `ShellExecute`       | todo    |
| `createPlatformNotifier` (freedesktop/portal)       | toast notifications (or tray balloon)             | todo    |
| `crash_handler` (POSIX signals + backtrace)         | `SetUnhandledExceptionFilter` + minidump           | todo    |
| `GpuStderrWatch` (stderr pipe)                      | same idea with `_pipe`/`_dup2`                     | todo    |
| `platform_info` (packageType etc.)                  | report "windows" / installer type                 | check   |

Phase 3 (shipping): app icon and version resource (`.rc`), installer (Inno Setup or MSIX),
own app ID / settings location if needed, yt-dlp/ffmpeg discovery on Windows
(`engine_manager.cpp` already has a `Q_OS_WIN` branch), CI release artifacts.

## Upstream workflows

Upstream's `snap.yml`, `appimage.yml`, `release.yml` are kept (deleting them would be a
merge conflict each time they change) but should be **disabled in the GitHub Actions UI** of
`origin`: they need Ktechpit's secrets and publish Linux packages.
