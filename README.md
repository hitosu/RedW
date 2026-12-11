<p align="center">
  <img src="screenshots/banner.png" alt="Red: YouTube, in a real desktop app" width="100%">
</p>

<p align="center">
  <b>RedW</b>: the Windows port of <a href="https://github.com/keshavbhatt/red">Red</a>.<br>
  A living-room TV mode, ad and tracker blocking, SponsorBlock, media keys, a mini player and a
  real download manager, lightweight and native, built with Qt&nbsp;6.
</p>

<p align="center">
  <img src="screenshots/00-hero.png" alt="Red in desktop mode" width="100%">
</p>

> RedW is a community fork of Red by Keshav Bhatt (Ktechpit) that builds and runs on
> Windows. It follows upstream closely. It has no accounts, plans or limits. It is not an
> official Ktechpit build: please report RedW problems here, not upstream.

## Status

Work in progress. There is no Windows release yet; build it from source (below). The first
builds use no-op stand-ins for the Linux desktop integration (media controls, taskbar
progress, notifications, keeping the screen awake); native Windows versions are on the way.
Progress is tracked in [port/PORT.md](port/PORT.md#status-and-roadmap).

## Features

**Three modes**
- **Desktop**: the full YouTube site, signed in, themed light / dark / system.
- **Music** (Ctrl+M): YouTube Music in the same window, playing on while you browse, with media
  keys, tray and desktop media controls, and audio downloads one click away.
- **TV** (Ctrl+T): YouTube's smart-TV interface with keyboard, mouse and gamepad control,
  full screen by default.

**Blocking**
- Ads stripped from player and feed responses before YouTube renders them, plus a tiny
  network-level list for ad and analytics networks. Playback hosts are never touched.
- SponsorBlock: skip or mark eight segment categories, with progress-bar markers.
- Return YouTube Dislike, Hide Shorts.

**Downloads**
- Any video, playlist or channel: video, audio only (MP3 / M4A / Opus / FLAC / WAV) or the
  exact streams you pick, with subtitles, thumbnail, metadata and chapters embedded and
  sponsor segments cut out on request.
- Playlists are detected from any link; entries can be picked one by one.
- A queue with pause / resume / retry, notifications with *Show in folder*, and your YouTube
  sign-in reused for age-restricted or rate-limited videos.
- The download engine sets itself up on first use and keeps itself updated.

**Desktop integration**
- Media keys and desktop media controls (MPRIS), tray icon with playback controls, keeps the
  screen awake while playing, mini player (Ctrl+Shift+M), single instance with
  `red <youtube-link>` and `red --download <link>`.

## Screenshots

<table>
  <tr>
    <td width="50%"><img src="screenshots/01-tv.png" alt="TV mode"></td>
    <td width="50%"><img src="screenshots/02-downloads.png" alt="Downloads panel beside the page"></td>
  </tr>
  <tr>
    <td width="50%"><img src="screenshots/03-download-dialog.png" alt="Download dialog"></td>
    <td width="50%"><img src="screenshots/04-blocking.png" alt="Blocking settings"></td>
  </tr>
</table>

On Windows, desktop media controls go through the system media overlay instead of MPRIS
(in progress).

## Screenshots

<table>
  <tr>
    <td width="50%"><img src="screenshots/01-tv.png" alt="TV mode"></td>
    <td width="50%"><img src="screenshots/02-downloads.png" alt="Downloads panel beside the page"></td>
  </tr>
  <tr>
    <td width="50%"><img src="screenshots/03-download-dialog.png" alt="Download dialog"></td>
    <td width="50%"><img src="screenshots/04-blocking.png" alt="Blocking settings"></td>
  </tr>
</table>

## Building on Windows

You need:

- Visual Studio 2022 (or its Build Tools) with *Desktop development with C++*.
- Qt 6.11 or newer for `msvc2022_64` with the `qtwebengine`, `qtwebchannel` and
  `qtpositioning` modules, under `C:\Qt` (or point `REDW_QT` at the kit). One way:

  ```bat
  py -m pip install aqtinstall
  py -m aqt install-qt windows desktop 6.11.0 win64_msvc2022_64 -m qtwebengine qtwebchannel qtpositioning -O C:\Qt
  ```

Then, from a checkout on a Windows drive:

```bat
port\windows\build.cmd all      &rem build, unit tests, windeployqt into ..\deploy
port\windows\build.cmd run      &rem build, deploy and start
```

From WSL, `port/windows/build.sh [build|test|deploy|run|all]` mirrors the tree to
`C:\dev\RedW` and runs the same script there.

Downloads need ffmpeg; Red tells you if it is missing. `build.cmd portable` makes a
self-contained zip (yt-dlp, QuickJS and FFmpeg included); **More → Update components…** updates
those tools in place, in the portable folder or a normal install.

## How the port works

Everything RedW changes is under [port/](port/PORT.md), plus a few one-line edits to upstream
files marked `RedW-port` and listed in `port/upstream-edits.txt`. Upstream releases are
merged in with `port/scripts/sync-upstream.sh`; `port/scripts/check.sh` verifies the
port afterwards. [port/PORT.md](port/PORT.md) has the rules and the update procedure.

The source layout and design docs are upstream's: see `DOCS/README.md` and the
[upstream README](https://github.com/keshavbhatt/red#readme).

## Licence

GPL-3.0-or-later, like Red. Red's separately licensed account and licensing module
(see [LICENSING.md](LICENSING.md)) is not part of RedW: it is removed, along with the
interface that used it.

## Help

The [user guide](GUIDE.md) covers the window, TV mode, blocking, downloads, every setting,
the shortcuts and common problems (it is written for the Linux builds, but nearly all of it
applies). RedW bugs and requests go to the [RedW issues](https://github.com/hitosu/RedW/issues);
please attach the diagnostics from *About Red, Copy*.

<sub>YouTube is a trademark of Google LLC. Red and RedW are independent clients and are not
affiliated with, endorsed by, or sponsored by YouTube or Google.</sub>
