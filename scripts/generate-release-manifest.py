#!/usr/bin/env python3
"""Generate SHA256SUMS.txt and latest.json for TransAI GitHub Releases."""

from __future__ import annotations

import argparse
import datetime
import hashlib
import json
import pathlib
import sys


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            chunk = f.read(1024 * 1024)
            if not chunk:
                break
            h.update(chunk)
    return h.hexdigest()


def classify_asset(filename: str) -> tuple[str, str] | None:
    lower = filename.lower()
    if lower.endswith("-win64-setup.exe") or ("win" in lower and lower.endswith(".exe")):
        return ("windows-x64", "exe")
    if lower.endswith("-win64.zip"):
        return ("windows-x64", "zip")
    if lower.endswith("-linux-x86_64.appimage"):
        return ("linux-x64-appimage", "appimage")
    if lower.endswith("-linux-x86_64.tar.gz"):
        return ("linux-x64-tarball", "tar.gz")
    if lower.endswith("-macos-universal.zip"):
        return ("macos-universal", "zip")
    return None


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tag", required=True, help="Release tag, e.g. v1.0.0")
    parser.add_argument("--repo", default="abelxiaoxing/TransAI", help="GitHub owner/repo")
    parser.add_argument("--dist-dir", required=True, help="Directory holding release artifacts")
    parser.add_argument("--notes-zh", default="", help="Chinese release notes")
    parser.add_argument("--notes-en", default="", help="English release notes")
    parser.add_argument("--notes-zh-file", default="", help="File containing Chinese release notes")
    parser.add_argument("--notes-en-file", default="", help="File containing English release notes")
    args = parser.parse_args()

    dist_dir = pathlib.Path(args.dist_dir).resolve()
    if not dist_dir.is_dir():
        print(f"Error: dist dir does not exist: {dist_dir}", file=sys.stderr)
        return 1

    notes_zh = args.notes_zh
    if args.notes_zh_file:
        notes_zh = pathlib.Path(args.notes_zh_file).read_text(encoding="utf-8").strip()
    notes_en = args.notes_en
    if args.notes_en_file:
        notes_en = pathlib.Path(args.notes_en_file).read_text(encoding="utf-8").strip()

    tag = args.tag.strip()
    version = tag[1:] if tag.lower().startswith("v") else tag
    base_download = f"https://github.com/{args.repo}/releases/download/{tag}"

    assets: dict[str, dict[str, object]] = {}
    checksum_lines: list[str] = []

    for entry in sorted(dist_dir.iterdir(), key=lambda p: p.name):
        if not entry.is_file():
            continue
        classified = classify_asset(entry.name)
        if classified is None:
            continue
        key, kind = classified
        digest = sha256_file(entry)
        size = entry.stat().st_size
        checksum_lines.append(f"{digest}  {entry.name}")
        # Prefer Windows .exe installer over .zip if both are present in dist_dir.
        if key in assets and assets[key]["kind"] == "exe" and kind != "exe":
            continue
        assets[key] = {
            "name": entry.name,
            "url": f"{base_download}/{entry.name}",
            "sha256": digest,
            "size": size,
            "kind": kind,
        }

    if not assets:
        print(f"Error: no recognized release archives found in {dist_dir}", file=sys.stderr)
        return 1

    sums_path = dist_dir / "SHA256SUMS.txt"
    sums_path.write_text("\n".join(checksum_lines) + "\n", encoding="utf-8", newline="\n")

    manifest = {
        "version": version,
        "tag": tag,
        "publishedAt": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "releaseUrl": f"https://github.com/{args.repo}/releases/tag/{tag}",
        "notesZh": notes_zh,
        "notesEn": notes_en,
        "assets": assets,
    }
    manifest_path = dist_dir / "latest.json"
    manifest_path.write_text(
        json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
        encoding="utf-8",
        newline="\n",
    )

    print(f"Wrote {sums_path} ({len(checksum_lines)} entries)")
    print(f"Wrote {manifest_path} (version={version}, assets={list(assets.keys())})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
