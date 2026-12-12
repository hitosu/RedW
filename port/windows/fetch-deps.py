#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
r"""Fetches the runtime tools the portable build ships, into <out>/engine and <out>/licenses:

  yt-dlp.exe (+ yt-dlp.version)  github.com/yt-dlp/yt-dlp, latest release, SHA-256 checked
  qjs.exe (+ qjs.version)        github.com/quickjs-ng/quickjs, latest release (JS runtime for yt-dlp),
                                 SHA-256 checked (the releases API's asset digest)
  ffmpeg.exe, ffprobe.exe + DLLs github.com/BtbN/FFmpeg-Builds, newest "nX.Y-latest-win64-gpl-shared"
                                 release build (shared: one set of DLLs instead of two 170 MB
                                 static exes), SHA-256 checked

The layout matches what Red's EngineManager installs into <AppData>/engine, so the
app treats the bundled copies as its own (and updates them in place).

    python fetch-deps.py --out C:\dev\RedW\deps [--refresh] [--max-age-hours 24]

A local rebuild reuses <out> as it is when every file is there and the last check is
younger than --max-age-hours (default 24): no network, no GitHub API calls (60 an hour
without a token). --refresh, REDW_DEPS_REFRESH=1 or CI (env CI) always check and fetch.
"""
import argparse
import hashlib
import io
import json
import os
import re
import sys
import time
import urllib.request
import zipfile

UA = {"User-Agent": "RedW-build (+https://github.com/hitosu/RedW)"}


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=600) as r:
        return r.read(), r.geturl()


def sha256(data):
    return hashlib.sha256(data).hexdigest()


def sums_table(text):
    out = {}
    for line in text.splitlines():
        parts = line.split()
        if len(parts) >= 2:
            out[parts[-1].lstrip("*")] = parts[0].lower()
    return out


def write(path, data):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(data)


def ytdlp(engine, lic):
    _, final = get("https://github.com/yt-dlp/yt-dlp/releases/latest")
    tag = final.rstrip("/").rsplit("/", 1)[-1]
    base = f"https://github.com/yt-dlp/yt-dlp/releases/download/{tag}/"
    sums = sums_table(get(base + "SHA2-256SUMS")[0].decode())
    exe, _ = get(base + "yt-dlp.exe")
    if sums.get("yt-dlp.exe") != sha256(exe):
        sys.exit("fetch-deps: yt-dlp.exe SHA-256 mismatch")
    write(os.path.join(engine, "yt-dlp.exe"), exe)
    write(os.path.join(engine, "yt-dlp.version"), tag.encode())
    write(os.path.join(lic, "yt-dlp.txt"),
          f"yt-dlp {tag}: https://github.com/yt-dlp/yt-dlp (Unlicense; bundled dependencies under their own licences, see the project)\n".encode())
    print("yt-dlp", tag)


def quickjs(engine, lic):
    # The releases API gives the tag and each asset's SHA-256 digest (the app's
    # "Update components" does the same, port/src/redw/component_updater.cpp).
    headers = {**UA, "Accept": "application/vnd.github+json"}
    # Unauthenticated API calls are limited to 60 an hour per IP (shared CI runners hit it);
    # CI passes its GITHUB_TOKEN.
    if os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    req = urllib.request.Request("https://api.github.com/repos/quickjs-ng/quickjs/releases/latest",
                                 headers=headers)
    with urllib.request.urlopen(req, timeout=600) as r:
        release = json.load(r)
    tag = release["tag_name"]
    asset = next((a for a in release["assets"] if a["name"] == "qjs-windows-x86_64.exe"), None)
    if asset is None:
        sys.exit("fetch-deps: the latest QuickJS release has no qjs-windows-x86_64.exe")
    digest = asset.get("digest") or ""
    if not digest.startswith("sha256:"):
        sys.exit("fetch-deps: the QuickJS release publishes no SHA-256 for qjs-windows-x86_64.exe")
    exe, _ = get(asset["browser_download_url"])
    if digest[len("sha256:"):].lower() != sha256(exe):
        sys.exit("fetch-deps: qjs-windows-x86_64.exe SHA-256 mismatch")
    write(os.path.join(engine, "qjs.exe"), exe)
    write(os.path.join(engine, "qjs.version"), tag.encode())
    write(os.path.join(lic, "quickjs-ng.txt"),
          f"QuickJS-ng {tag}: https://github.com/quickjs-ng/quickjs (MIT)\n".encode())
    print("quickjs", tag)


def ffmpeg(engine, lic):
    base = "https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/"
    sums = sums_table(get(base + "checksums.sha256")[0].decode())
    pat = re.compile(r"^ffmpeg-n(\d+)\.(\d+)-latest-win64-gpl-shared-\1\.\2\.zip$")
    candidates = sorted(((int(m[1]), int(m[2]), n) for n in sums if (m := pat.match(n))), reverse=True)
    if not candidates:
        sys.exit("fetch-deps: no ffmpeg release build in BtbN's latest release")
    name = candidates[0][2]
    data, _ = get(base + name)
    if sums[name] != sha256(data):
        sys.exit(f"fetch-deps: {name} SHA-256 mismatch")
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for member in z.namelist():
            leaf = member.rsplit("/", 1)[-1]
            if "/bin/" in member and (leaf in ("ffmpeg.exe", "ffprobe.exe") or leaf.endswith(".dll")):
                write(os.path.join(engine, leaf), z.read(member))
            elif leaf == "LICENSE.txt":
                write(os.path.join(lic, "ffmpeg-LICENSE.txt"), z.read(member))
    write(os.path.join(engine, "ffmpeg.version"), name.encode())
    write(os.path.join(lic, "ffmpeg.txt"),
          f"FFmpeg {name}: GPL build from https://github.com/BtbN/FFmpeg-Builds; source: https://ffmpeg.org/\n".encode())
    print("ffmpeg", name)


STAMP = "fetched.stamp"
REQUIRED = ("yt-dlp.exe", "yt-dlp.version", "qjs.exe", "qjs.version",
            "ffmpeg.exe", "ffprobe.exe", "ffmpeg.version")


def fresh(out, engine, max_age_hours):
    """The age in hours of a complete earlier fetch, or None when a fetch is needed."""
    try:
        with open(os.path.join(out, STAMP), encoding="ascii") as f:
            checked = float(f.read().strip())
    except (OSError, ValueError):
        return None
    if not all(os.path.isfile(os.path.join(engine, name)) for name in REQUIRED):
        return None
    age = (time.time() - checked) / 3600
    return age if 0 <= age < max_age_hours else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--refresh", action="store_true", help="check for new releases now")
    ap.add_argument("--max-age-hours", type=float, default=24.0)
    args = ap.parse_args()
    engine = os.path.join(args.out, "engine")
    lic = os.path.join(args.out, "licenses")
    refresh = args.refresh or os.environ.get("REDW_DEPS_REFRESH") == "1" or bool(os.environ.get("CI"))
    if not refresh:
        age = fresh(args.out, engine, args.max_age_hours)
        if age is not None:
            versions = []
            for name in ("yt-dlp.version", "qjs.version", "ffmpeg.version"):
                with open(os.path.join(engine, name), encoding="utf-8") as f:
                    versions.append(f.read().strip())
            print(f"fetch-deps: reusing {args.out} (checked {age:.1f} h ago: {', '.join(versions)}); "
                  "--refresh or REDW_DEPS_REFRESH=1 to check now")
            return
    # A stale stamp must not survive a failed fetch.
    try:
        os.remove(os.path.join(args.out, STAMP))
    except OSError:
        pass
    ytdlp(engine, lic)
    quickjs(engine, lic)
    ffmpeg(engine, lic)
    write(os.path.join(args.out, STAMP), f"{time.time():.0f}\n".encode())


if __name__ == "__main__":
    main()
