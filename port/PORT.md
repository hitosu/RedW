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
Do not push upstream's `v*` tags to `origin` (RedW releases are tagged `redw-v*`).

## The rules

1. **Port code lives under `port/`** (and port-owned workflows are `.github/workflows/redw-*.yml`).
   `README.md` is fully port-owned: `.gitattributes` marks it `merge=ours`, so merges keep
   RedW's README. When upstream's README changes, copy its *Features* section over by hand.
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
* **All licensing UI is removed in place**: the "Account & licence…" action and menu entry,
  `showAccount`, the upgrade and download-limit prompts, the `LicenseService` the main window
  created, the download gating in `DownloadsHub` (its constructor no longer takes a
  `LicenseService`), the `account`/`plans` debug hooks, and the licence-module clause of the
  About legal notice. Files: see `port/upstream-edits.txt`. If upstream adds new licensing
  UI or calls, remove those too, the same way. The build fails on any leftover call, because
  `LicenseService`/`AccountDialog` no longer exist.
* `port/shim/core/licensing/daily_allowance.h` is the one shim left: `core::Settings` (not UI)
  still stores upstream's free-download counter type. It is never used for anything.
* `port/windows/build.sh` (WSL) / `build.cmd` (native) build, test, and package.

## Licensing

Red is GPL-3.0-or-later **except** its account/licence/allowance module, which is under the
*Ktechpit Licensing Module License* (`LICENSING.md`, `REUSE.toml`). That licence forbids
modifying, bypassing or redistributing the module, and `LICENSING.md` requires a fork that
ships builds to **leave the module out, replace what it provides, and never contact
Ktechpit's licence servers**. RedW has no paid tier, so nothing replaces it: the module is
deleted and the UI that called it is removed. The paths are read from upstream's `REUSE.toml`, so if upstream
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

`build.sh portable` makes `C:\dev\RedW\RedW-<ver>-portable-x64.zip`; `build.sh installer` also
makes `RedW-<ver>-setup-x64.exe` from the same staging folder (`port/windows/installer.iss`,
Inno Setup 6, found via `REDW_ISCC`, PATH, Program Files or `C:\dev\InnoSetup6`). The
installer is per-user (`%LOCALAPPDATA%\Programs\RedW`, `PrivilegesRequired=lowest`) and keeps
the portable layout (`portable.txt`, data in `data\`), since that folder is user-writable;
its AppId GUID must never change (upgrades and uninstall key off it).

Both steps also make a **minimal** flavour: `RedW-<ver>-minimal-portable-x64.zip` and
`RedW-<ver>-minimal-setup-x64.exe` (`/DFlavor=-minimal`, same AppId), staged in
`portable-minimal\RedW` as the full package minus `data\` and the tools' licence files. With no
`data\` it never overwrites the user's tools, so installing or unzipping it over an existing copy
is an app-only update. On start, `redw::addUpdateComponentsAction` checks
`redw::componentsMissing()` (no download engine, no JS runtime or no FFmpeg found, ours or the
system's) and opens Update components in first-run mode (`startSetup()`): once the check ends it
installs what is missing without waiting for a click; a system FFmpeg or JS runtime on PATH is
used as is. Skipped under `QStandardPaths::isTestModeEnabled()` (tst_smoke). Packaging also
drops `qtwebengine_devtools_resources.pak` (11 MB; Red never opens DevTools). fetch-deps.py
sends `GITHUB_TOKEN` to the releases API when set (CI does; unauthenticated is 60 calls/hour).
Locally it reuses `C:\dev\RedW\deps` for 24 hours after a complete fetch (`deps\fetched.stamp`):
no network on rebuilds. `--refresh`, `REDW_DEPS_REFRESH=1` or `CI` set always check and fetch. `red.ico` is packed
from upstream's PNGs by `port/windows/make-ico.py` and embedded via `port/windows/red.rc`.

The source is mirrored to `C:\dev\RedW\src` (MSVC cannot use `\\wsl.localhost` paths);
edit in WSL, never in the mirror. CI: `.github/workflows/redw-windows.yml`.

## Encrypted cookie store

Qt WebEngine on Windows stores cookie values in plain text (Chromium's os_crypt is not
used), so the profile's `Cookies` file was a copy of the Google session. On Windows the
profile now runs with `NoPersistentCookies` and `port/src/redw/secure_cookies.*` keeps the
cookies in `<profile>\Cookies.redw`, encrypted with DPAPI for the current Windows user
(entropy `RedW browser cookie store v1`): mirrored through `cookieAdded`/`cookieRemoved`,
written 1.5 s after a change and on quit, restored with `setCookie()` before the first page
loads (the store queues them). Host-only cookies (`__Host-*`) are restored without a domain,
from their host's origin. An old plain `Cookies` database is imported once and deleted.
`CookieExporter::seed()` hands the restored cookies to the download path and the theme
cookie logic, which read them synchronously at start-up. The file does not open for another
Windows user or on another PC (that copy starts signed out); "Sign out and clear session"
deletes it with the rest of the profile. Tests: `tst_secure_cookies` (format, DPAPI,
tampering), `tst_secure_cookie_store` (GUI: a real cookie store, restart, `__Host-` cookie).
Debug: `QT_LOGGING_RULES=redw.cookies.debug=true` logs counts and cookie keys (never values).

## Updating components

The overflow menu's **Update components…** (Windows only) updates the tools in
`core::engineDirectory()` (portable: `<exe>\data\app\engine`) in place, done by red.exe itself
(no Python or other tools on the user's machine; the only external program is Windows' own
`%SystemRoot%\System32\tar.exe`, resolved with `GetSystemDirectoryW`, to unpack FFmpeg's zip):

| component | source | version file |
|-----------|--------|--------------|
| yt-dlp | upstream's `EngineManager` (`checkForUpdates`/`update`); "system" if the user chose a system yt-dlp | `yt-dlp.version` |
| QuickJS `qjs.exe` | `api.github.com/repos/quickjs-ng/quickjs/releases/latest`: tag + the asset's SHA-256 `digest` (no digest: refused) | `qjs.version` (missing = "unknown") |
| FFmpeg (`ffmpeg.exe`, `ffprobe.exe`, DLLs) | BtbN `latest` release: newest `ffmpeg-nX.Y-latest-win64-gpl-shared-X.Y.zip` in `checksums.sha256`; newer = name differs | `ffmpeg.version` (the asset name) |

FFmpeg is managed only when it lives in the engine directory; a system FFmpeg is shown as
such, with "Install bundled copy" (the engine directory is searched before PATH).
Downloads go to `update-XXXXXX` in the engine directory and are SHA-256-checked before
anything is unpacked or replaced. Files are swapped all-or-nothing (`*.new` → rename old to
`*.old` → rename new → delete `*.old`, rolled back on failure); a file in use (a running
download) stops the update with "wait for downloads to finish". Afterwards
`EngineManager::initialize()` re-detects the binaries. `port/windows/fetch-deps.py` does the
same downloads at build time (and writes `qjs.version`). Code: `port/src/redw/component_updater.*`
(logic, `red_services`, tested by `port/tests/tst_component_updater.cpp`) and
`update_components_dialog.*` (UI, `red_ui`); `REDW_DEBUG_OPEN=update-components` opens the
dialog at startup (screenshots).

## Status and roadmap

Phase 1 (minimal): builds on Windows with upstream's generic (no-op) platform stubs. Done.

Phase 2 (full functions): one backend per file in `port/platform/windows/`, each named in
`REDW_WIN_BACKENDS` in `port/cmake/windows.cmake`, which drops upstream's `<name>_generic.cpp`
and builds `<name>_win.cpp` instead. Done:

| upstream interface (Linux backend)           | Windows backend                                                                 | test |
|----------------------------------------------|---------------------------------------------------------------------------------|------|
| `ScreenInhibitor` (D-Bus)                    | power request (`PowerCreateRequest`, display + system), `SetThreadExecutionState` fallback | `tst_windows_platform` |
| `TaskbarProgress` (Unity launcher D-Bus)     | `ITaskbarList3` on the main window (looked up per call)                          | `tst_windows_taskbar` (GUI) |
| `MprisService` (MPRIS D-Bus)                 | System Media Transport Controls through a `MediaPlayer`'s controls (C++/WinRT)   | `tst_windows_media` (GUI) |
| `file_manager` (xdg portal)                  | `SHOpenFolderAndSelectItems`; web/mail links only                                 | `tst_windows_reveal` (GUI) |
| `createPlatformNotifier` (freedesktop/portal)| toasts (`toast_notifier.*`, one marked line in `notifier_factory.cpp`)          | `tst_windows_toast` (GUI) |
| `crash_handler` (POSIX signals + backtrace)  | `SetUnhandledExceptionFilter`, SIGABRT, CRT handlers; text report + minidump     | `tst_windows_crash` |
| `GpuStderrWatch` (stderr pipe)               | pipe on fd 2 and `STD_ERROR_HANDLE`, reader thread                               | `tst_windows_gpu_watch` |
| `platform_info` (packageType)                | `redw::packageType()`: installer / portable / native                            | `tst_windows_platform` |

Notes:
- Media controls: an unpackaged app has no window-free SMTC of its own; a
  `Windows.Media.Playback.MediaPlayer` with its command manager off provides one. Items are
  published as Music (like Chromium) so the overlay shows the channel under the title. Windows
  names the app from red.exe's version resource (`port/windows/version.rc.in`, FileDescription
  "RedW").
- Notifications: Windows shows toasts from an unpackaged app only under an AppUserModelID it
  knows. RedW writes `HKCU\Software\Classes\AppUserModelId\RedW` (DisplayName, IconUri =
  `<cache>\notifications\app-icon.png`) on start; the installer owns the same key so uninstall
  removes it. `ToastNotifier.Setting()` throws "Element not found" for such an AUMID although
  toasts show, so only a definite "disabled" turns them off. Clicks arrive through the toast's
  `Activated` event while RedW runs (no COM activator).
- GPU watch: Windows pipes do not work with `QSocketNotifier`; a reader thread posts to the GUI
  thread. On exit the blocking read is cancelled (`CancelSynchronousIo`), since web engine
  processes may still hold the write end.
- Open link (`port/src/redw/open_link_bar.h`, red_ui): Ctrl+L and the first item of the ⋮
  menu, one marked line in `main_window.cpp`. A bar over the top of the page (the app has no
  address bar) takes a YouTube link or a bare video id; anything else gets a hint, not a search.
- Watch list hover card: its own tip window beside the list (QToolTip places itself under the
  cursor and cannot be moved). Length and upload date come from the video's watch page, read
  once when it is added (`watchPageDetails`), kept in the JSON and never refreshed; a page
  without them is retried at the next start.
- Watch list (`port/src/redw/watch_list.h`, `watch_list_panel.h`): the model and its JSON
  file in red_web, the rail panel in red_ui. Hooks, one marked line each: the rail's spare
  stretch between the mini player and Settings (`side_rail.cpp`), the link menu
  (`web_view.cpp`), Shift+click, which Chromium sends as a user-initiated "new window"
  (`web_page.cpp`), and the main view's URL and open (`main_window.cpp`). One list for every
  profile: `watchlist.json` sits in the default profile's data folder (portable:
  `data\app`), pictures in `watchlist-pictures`; windows on other profiles follow the file.
  Titles come from YouTube's oEmbed endpoint, pictures from i.ytimg.com.
- Two-GPU laptops: Qt's Direct3D 11 renderer takes the first DXGI adapter (usually the
  integrated GPU), and Qt WebEngine passes Chromium that adapter (`--use-adapter-luid`) only
  for Qt Quick on D3D11, not for a widgets app. On an Iris Xe + RTX laptop, video pages then
  flicker while the mouse moves over the unfocused window. `port/src/redw/graphics_adapter.cpp`
  pins both (`QT_D3D_ADAPTER_INDEX` and `--use-adapter-luid=<high>,<low>`, decimal) to the
  high-performance adapter, or to the one chosen in Settings ("Graphics chip", key
  `advanced/graphicsAdapter`). Measured: 0 flickers on the RTX, about 40 in 500 frames on the
  Iris Xe even with both pinned to it.
- Crash reports go to `<cache>\last-crash.txt` (read and removed by the next start, shown in
  Diagnostics and bug reports) and `<cache>\last-crash.dmp`.
- `port/platform` (not `port/`) is on red_platform's include path: `port/VERSION` would shadow
  `<version>` on a case-insensitive disk.

Phase 3 (shipping): app icon and version resource, per-user installer, portable and minimal
packages, CI releases. Done.

## Upstream workflows

Upstream's workflows (`snap.yml`, `appimage.yml`, `release.yml`, and any it adds later)
build and publish Linux packages, so the port removes them: `redw_module_paths`
(`port/scripts/lib.sh`) lists every `.github/workflows/*` not named `redw-*`, so
`strip-module.sh` deletes them during `sync-upstream.sh` like the licensing module, and
`check.sh` fails if one is present. A modify/delete conflict on one of them resolves by
deleting it.
