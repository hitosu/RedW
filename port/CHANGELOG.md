# RedW changelog

Changes of the Windows port itself. Upstream's changes are in `CHANGELOG.md`. The newest
section becomes the release notes when `.github/workflows/redw-windows.yml` publishes
a release (a new upstream version, or a bump of `port/VERSION`).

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
- Security: the YouTube sign-in is stored encrypted for the current Windows user, and
  downloads receive only YouTube's cookies; temporary cookie files no longer go to the
  system temp folder.
