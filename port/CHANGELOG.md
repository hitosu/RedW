# RedW changelog

Changes of the Windows port itself. Upstream's changes are in `CHANGELOG.md`. The newest
section becomes the release notes when `.github/workflows/redw-windows.yml` publishes
a release (a new upstream version, or a bump of `port/VERSION`).

## 10.4.1-3

- Media keys and the Windows media overlay: title, channel, artwork, play/pause, next and
  previous, and the playback position.
- Windows notifications, with *Show in folder*, when a download finishes.
- The screen stays on while a video plays (on by default; Settings, "Keep the screen awake while a video plays").
- Optional playback progress on the taskbar button.
- *Show in folder* opens Explorer with the file selected.
- A crash leaves a report for the next start's Diagnostics and bug report.
- When the graphics driver keeps losing its context, the app turns off hardware video decoding, then hardware acceleration, and restarts, as on Linux.
- Diagnostics show whether RedW was installed or is portable.
- red.exe carries a version resource (shown in Explorer's file properties).
- Security: only YouTube's own pages may read the clipboard.

## 10.4.1-2

- Minimal installer and portable package: the same app at about half the size, without the
  download tools. On first launch it uses the ones already installed on the computer and
  downloads the rest. Installed (or unzipped) over an existing RedW, it updates the app and
  keeps settings, sign-in and download tools.
- Smaller packages: the web inspector resources are no longer included.
- Security: the YouTube sign-in is stored encrypted for the current Windows user, and
  downloads receive only YouTube's cookies; temporary cookie files no longer go to the
  system temp folder.

## 10.4.1-1

First Windows release.

- Builds and runs on Windows (MSVC, Qt 6.11.3).
- Installer: per-user setup (no admin rights) with a Start menu shortcut and an uninstaller;
  installs the same self-contained package.
- Portable package: unzip and run; settings, sign-in and data stay in `data\` next to
  `red.exe`. Bundles the Visual C++ runtime, the download engine, its JavaScript runtime
  and the media converter.
- "Update components…" in the More menu updates the download engine, its JavaScript
  runtime and the media converter in place.
- Fix: signed-in downloads could not read the YouTube cookies on Windows.
- Security: only web and mail links are handed to Windows (no other link types), and
  JavaScript runtime downloads are checked against their SHA-256 checksum.
