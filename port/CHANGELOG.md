# RedW changelog

Changes of the Windows port itself. Upstream's changes are in `CHANGELOG.md`. The newest
section becomes the release notes when `.github/workflows/redw-windows.yml` publishes
a release (a new upstream version, or a bump of `port/VERSION`).

## 10.4.1-1

First Windows release.

- Builds and runs on Windows (MSVC, Qt 6.11.3).
- Portable package: unzip and run; settings, sign-in and data stay in `data\` next to
  `red.exe`. Bundles the Visual C++ runtime, the download engine (yt-dlp), its
  JavaScript runtime (QuickJS) and the media converter (FFmpeg).
- "Update components…" in the More menu updates yt-dlp, QuickJS and FFmpeg in place.
- No accounts, plans or download limits; no Ktechpit services.
- Fix: signed-in downloads could not read the YouTube cookies on Windows.
- Security: only web and mail links are handed to Windows (no other link types), and
  QuickJS downloads are checked against their SHA-256 checksum.
