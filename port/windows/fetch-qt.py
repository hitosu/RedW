#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 RedW contributors
# SPDX-License-Identifier: GPL-3.0-or-later
r"""Installs a Qt kit for RedW from Qt's public online repository, no Qt account needed.

aqtinstall 3.3.0 (and so jurplel/install-qt-action) cannot read the per-arch repository
layout Qt uses since 6.11, so this does the same job for the few packages RedW needs:
qtbase & co., Qt WebChannel, Qt Positioning, and Qt WebEngine (an "extension" since 6.8).
Archives are checked against the repository's SHA-1 files and unpacked with 7-Zip when
it is installed (GitHub's runners have it), else with Windows' own tar.exe: its bsdtar
reads 7z, but the one in Windows Server 2022 has no LZMA codec.

    python fetch-qt.py [--version 6.11.3] [--arch msvc2022_64] [--root C:\dev\Qt]

Result: <root>\<version>\<arch> (pass it as REDW_QT / CMAKE_PREFIX_PATH).
Downloads are cached in <root>\_downloads\<version>.
"""
import argparse
import hashlib
import os
import shutil
import subprocess
import sys
import urllib.request
import xml.etree.ElementTree as ET

REPO = "https://download.qt.io/online/qtsdkrepository/windows_x86"
ADDONS = ["qtwebchannel", "qtpositioning"]
EXTENSIONS = ["qtwebengine"]
SKIP_ARCHIVES = ("debug-symbols", "qtdoc")


def extractor():
    """7-Zip if present, else System32\\tar.exe (never a tar from PATH, e.g. Git's GNU tar)."""
    candidates = [shutil.which("7z")] + [
        os.path.join(os.environ.get(var, ""), "7-Zip", "7z.exe")
        for var in ("ProgramFiles", "ProgramW6432")
    ]
    for exe in candidates:
        if exe and os.path.isfile(exe):
            return lambda path, target: [exe, "x", "-y", "-bso0", "-bsp0", f"-o{target}", path]
    tar = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32", "tar.exe")
    return lambda path, target: [tar, "-xf", path, "-C", target]


def get(url):
    with urllib.request.urlopen(url, timeout=300) as r:
        return r.read()


def packages(base):
    root = ET.fromstring(get(base + "Updates.xml"))
    out = {}
    for p in root.iter("PackageUpdate"):
        split = lambda s: [x.strip() for x in (s or "").split(",") if x.strip()]
        out[p.findtext("Name")] = dict(
            version=p.findtext("Version"),
            archives=split(p.findtext("DownloadableArchives")),
            deps=split(p.findtext("Dependencies")),
        )
    return out


def resolve(pk, wanted, suffix):
    seen, order = set(), []

    def visit(name):
        if name in seen or name not in pk:
            return
        seen.add(name)
        for dep in pk[name]["deps"]:
            if dep.endswith(suffix) and "debug" not in dep:
                visit(dep)
        order.append(name)

    for name in wanted:
        if name not in pk:
            sys.exit(f"fetch-qt: package not in repository: {name}")
        visit(name)
    return order


def fetch(base, pk, names, cache):
    files = []
    for name in names:
        info = pk[name]
        for archive in info["archives"]:
            if any(s in archive for s in SKIP_ARCHIVES):
                continue
            fn = info["version"] + archive
            dest = os.path.join(cache, fn)
            url = f"{base}{name}/{fn}"
            expect = get(url + ".sha1").decode().split()[0].strip()
            if os.path.exists(dest):
                with open(dest, "rb") as f:
                    if hashlib.sha1(f.read()).hexdigest() == expect:
                        print("cached ", fn, flush=True)
                        files.append(dest)
                        continue
            data = get(url)
            got = hashlib.sha1(data).hexdigest()
            if got != expect:
                sys.exit(f"fetch-qt: SHA-1 mismatch for {fn}: {got} != {expect}")
            with open(dest, "wb") as f:
                f.write(data)
            print(f"fetched {fn} ({len(data) // 1048576} MiB)", flush=True)
            files.append(dest)
    return files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--version", default="6.11.3")
    ap.add_argument("--arch", default="msvc2022_64")
    ap.add_argument("--root", default=r"C:\dev\Qt")
    args = ap.parse_args()

    v = args.version.replace(".", "")
    suffix = f"win64_{args.arch}"
    kit = os.path.join(args.root, args.version, args.arch)
    cache = os.path.join(args.root, "_downloads", args.version)
    os.makedirs(cache, exist_ok=True)
    os.makedirs(kit, exist_ok=True)

    archives = []
    base = f"{REPO}/desktop/qt6_{v}/qt6_{v}_{args.arch}/"
    pk = packages(base)
    wanted = [f"qt.qt6.{v}.{suffix}"] + [f"qt.qt6.{v}.addons.{a}.{suffix}" for a in ADDONS]
    archives += fetch(base, pk, resolve(pk, wanted, suffix), cache)
    for ext in EXTENSIONS:
        base = f"{REPO}/extensions/{ext}/{v}/{args.arch}/"
        pk = packages(base)
        archives += fetch(base, pk, resolve(pk, [f"extensions.{ext}.{v}.{suffix}"], suffix), cache)

    command = extractor()
    for path in archives:
        name = os.path.basename(path)
        # d3dcompiler / opengl32sw ship as bare DLLs; they belong in bin\.
        target = os.path.join(kit, "bin") if ("d3dcompiler" in name or "opengl32sw" in name) else kit
        os.makedirs(target, exist_ok=True)
        subprocess.run(command(path, target), check=True)
        print("unpacked", name, flush=True)

    print(f"Qt {args.version} {args.arch}: {kit}")


if __name__ == "__main__":
    main()
