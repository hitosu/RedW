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
> Windows. It follows upstream closely. It is not an official Ktechpit build: please report
> RedW problems here, not upstream.

## Download

Get the latest build from [Releases](https://github.com/hitosu/RedW/releases) (Windows 10
1809 or newer, x64):

- **`RedW-<version>-setup-x64.exe`**: run it and follow the steps. It installs for your user
  only (no administrator rights), adds RedW to the Start menu, and can be removed from
  Settings → Apps.
- **`RedW-<version>-portable-x64.zip`**: unzip anywhere (a USB stick works) and run
  `RedW\red.exe`.

Both include everything RedW needs; nothing else has to be installed. Settings, your
YouTube sign-in and the download tools are kept in the `data` folder next to `red.exe`.
Downloads go to `Downloads\Red` (changeable in Settings). **More → Update components…** keeps the
download tools current.

Each also comes as a **minimal** version (`RedW-<version>-minimal-setup-x64.exe`,
`RedW-<version>-minimal-portable-x64.zip`), about half the size, without the download
tools. On first launch it uses the ones already installed on the computer and downloads the
rest. It is also the quickest way to update: install it over an existing RedW, or unzip it over
a portable copy; the `data` folder (settings, sign-in, download tools) is kept.

## Status

Browsing, TV and Music modes and downloads work, and so does the Windows desktop integration:
media keys and the Windows media overlay, notifications with *Show in folder*, the screen kept
awake while a video plays, playback progress on the taskbar button, and crash reports for bug
reports. Details are in [port/PORT.md](port/PORT.md#status-and-roadmap).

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
- Media keys and desktop media controls (on Windows: the system media overlay),
  tray icon with playback controls, keeps the screen awake while playing, mini player
  (Ctrl+Shift+M), single instance with `red <youtube-link>` and `red --download <link>`.

**RedW on Windows**
- Self-contained: the download engine, its JavaScript runtime and the media converter come
  with it; there is nothing else to install.
- Portable: everything RedW stores stays in its own `data` folder; delete the folder and it
  is gone.
- **More → Update components…** updates the download engine, its JavaScript runtime and the
  media converter in place, checksum-verified.
- **Watch list** in the sidebar instead of a pile of tabs: Shift+click a video (or right-click,
  *Add to watch list*) to keep it for later; click to watch, drag to reorder, × to remove.
- **Open link** (Ctrl+L): paste a YouTube link copied from a browser and it opens in RedW.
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

## Privacy

RedW sends no telemetry, usage statistics or crash reports, and has no install or device ID.
Bug reports leave your machine only when you file them yourself, in your browser. Besides
YouTube and Google, it talks to:

| Service | Why | When | Turn off |
|---------|-----|------|----------|
| SponsorBlock (`sponsor.ajay.app`) | sponsor segments | each video; sends only a 4-character hash prefix of the video ID | Settings → Blocking → *Skip sponsored segments with SponsorBlock* |
| Return YouTube Dislike (`returnyoutubedislikeapi.com`) | dislike counts | each video; sends the video ID | Settings → Blocking → *Show dislike counts* |
| GitHub | download tool updates | at most daily, and when you use *Update components…* | Settings → Downloads → *Keep the download engine up to date automatically* |

Your YouTube sign-in is stored encrypted for your Windows user: a copy of the `data` folder
opens signed out for anyone else, or on another PC. Downloads that use your sign-in receive
only YouTube's cookies, not your whole Google account's.

## Building on Windows

You need:

- Visual Studio 2022 (or its Build Tools) with *Desktop development with C++*.
- Python 3 (only to fetch Qt and the bundled tools at build time; RedW itself never needs it).
- Qt 6.11 for `msvc2022_64` with Qt WebEngine, WebChannel and Positioning. Qt's online
  repository changed its layout in 6.11 and aqtinstall cannot read it yet, so use the port's
  fetcher (no Qt account needed; checksums verified):

  ```bat
  py -3 port\windows\fetch-qt.py --version 6.11.3 --root C:\dev\Qt
  ```

  `build.cmd` looks in `C:\dev\Qt` and `C:\Qt`; set `REDW_QT` to use another kit.
- For the installer only: Inno Setup 6 (`winget install JRSoftware.InnoSetup`).

Then, from a checkout on a Windows drive:

```bat
port\windows\build.cmd all        &rem build, unit tests, windeployqt into ..\deploy
port\windows\build.cmd run        &rem build, deploy and start
port\windows\build.cmd test-gui   &rem GUI tests
port\windows\build.cmd portable   &rem ..\RedW-<version>-portable-x64.zip
port\windows\build.cmd installer  &rem the zip and ..\RedW-<version>-setup-x64.exe
```

From WSL, `port/windows/build.sh <step>` mirrors the tree to `C:\dev\RedW\src` and runs the
same script there.

## Releases

Every push to `master` is built and tested by GitHub Actions
(`.github/workflows/redw-windows.yml`). The version is upstream's version plus a port revision
(`10.4.1-1`: Red 10.4.1, `port/VERSION` = 1). When a push brings a version that has no
release yet (an upstream update, or a bump of `port/VERSION`), the workflow tags
`redw-v<version>` and publishes the installer and the portable zip, with the newest section of
[port/CHANGELOG.md](port/CHANGELOG.md) as the notes.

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
