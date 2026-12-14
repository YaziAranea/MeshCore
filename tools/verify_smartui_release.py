#!/usr/bin/env python3
"""Check every public SmartUI asset against the exact source and build receipt.

No network, board or PlatformIO toolchain is needed. Use a clean checkout of the
release tag, plus either the 20 release assets or the 19 unpacked ZIP entries.
"""
from __future__ import annotations

import argparse
import json
from pathlib import Path
import re
import subprocess
import zipfile

import package_smartui_release as rel
from package_smartui_release import require


def verify_checksums(folder: Path) -> None:
    for suffix, table in ((".uf2", "SHA256SUMS.txt"), (".bin", "SHA256SUMS-ESP32.txt")):
        names = {n for n in rel.FIRMWARE_NAMES if n.endswith(suffix)}
        rows = (folder / table).read_text(encoding="ascii").splitlines()
        require(len(rows) == len(names) > 0, f"wrong row count: {table}")
        for row in rows:
            match = re.fullmatch(r"([0-9a-fA-F]{64})  ([A-Za-z0-9._-]+)", row)
            require(match is not None and match[2] in names, f"malformed, duplicate or unknown row: {table}")
            name = match[2]
            names.remove(name)
            path = folder / name
            require(path.is_file() and not path.is_symlink() and path.stat().st_size > 0
                    and rel.digest(path) == match[1].lower(), f"missing or corrupt firmware: {name}")
        require(not names, f"incomplete checksum list: {table}")


def verify(folder: Path, commit: str, channel: str, *, run: int | None = None,
           attempt: int | None = None, require_archive: bool = False) -> dict:
    policy = rel.publication_for(channel)
    epoch = rel.source_epoch(commit)
    names = set(rel.FIRMWARE_NAMES) | {
        rel.NOTES_NAME, "SHA256SUMS.txt", "SHA256SUMS-ESP32.txt", rel.usb_helper.HTML_NAME,
        rel.usb_helper.ZIP_NAME, rel.developer_kit.ZIP_NAME,
    }
    expected = names | {rel.MANIFEST_NAME}
    archive = folder / rel.ARCHIVE_NAME
    files = list(folder.iterdir())
    require(all(p.is_file() and not p.is_symlink() and p.stat().st_size > 0 for p in files),
            "bundle contains an empty, linked or nonregular asset")
    supplied = {p.name for p in files}
    require(len(expected) + 1 == rel.ASSET_COUNT and
            (supplied == (expected | {rel.ARCHIVE_NAME}) or
             (not require_archive and supplied == expected)), "unexpected or missing release assets")
    verify_checksums(folder)
    manifest = json.loads((folder / rel.MANIFEST_NAME).read_text(encoding="utf-8"))
    require(isinstance(manifest, dict), "expected a release manifest")
    fixed = {
        "schema_version": 2, "version": rel.VERSION, "tag": rel.TAG, "commit": commit,
        "distribution": rel.DISTRIBUTION, "embedded_source_identity_verified": True,
        "experimental": policy["prerelease"], "board_count": 7, "profile_count": 8,
        "firmware_count": 12, "asset_count": rel.ASSET_COUNT,
        "channel": channel, "publication": policy,
    }
    require(all(manifest.get(k) == v for k, v in fixed.items()), "wrong source, board counts or release channel")
    require((run is None) == (attempt is None), "provide both run ID and attempt")
    build = manifest.get("build")
    require(isinstance(build, dict), "missing build receipt")
    context = {}
    if run is not None or build.get("origin") == "github-actions":
        context = {
            "GITHUB_ACTIONS": "true", "GITHUB_REPOSITORY": rel.PUBLICATION["repository"],
            "GITHUB_SHA": commit, "GITHUB_RUN_ID": str(run if run is not None else build.get("run_id")),
            "GITHUB_RUN_ATTEMPT": str(attempt if attempt is not None else build.get("attempt")),
        }
    require(build == rel.build_evidence(commit, epoch, context), "wrong build receipt or run")
    require(manifest.get("files") == [rel.record(folder / name) for name in sorted(names)],
            "manifest payloads differ from the actual files")
    firmware = []
    for name in sorted(rel.FIRMWARE_NAMES):
        rel.validate_source_identity(folder / name, commit, epoch=epoch)
        firmware.append(rel.record(folder / name, **rel.firmware_metadata(name, commit)))
    require(manifest.get("firmware") == firmware, "firmware metadata or SHA-256 mismatch")
    notes = folder / rel.NOTES_NAME
    require(notes.read_bytes() == (rel.ROOT / rel.NOTES_NAME).read_bytes() and
            manifest.get("release_notes") == rel.record(notes, source_commit=commit),
            "release notes differ from the tagged source")
    html = folder / rel.usb_helper.HTML_NAME
    require(html.read_bytes() == rel.usb_helper.render() and manifest.get("usb_helper") ==
            rel.record(html, version=rel.usb_helper.VERSION), "USB Helper version or bytes mismatch")
    with zipfile.ZipFile(folder / rel.usb_helper.ZIP_NAME) as helper:
        require(helper.namelist().count(html.name) == 1 and helper.read(html.name) == html.read_bytes(),
                "offline Helper differs from standalone HTML")
    require(manifest.get("developer_kit") == rel.record(
        folder / rel.developer_kit.ZIP_NAME, source_commit=commit, cli_version=1,
        transport="companion-cli", companion_protocol_version=14, local_only=True),
        "Developer Kit receipt mismatch")
    if archive.exists():
        rel.verify_archive(archive, [folder / name for name in sorted(expected)])
    return build


def verify_remote(folder: Path, remote: dict, commit: str, *, draft: bool,
                  target_ref: dict | None = None) -> None:
    """Verify the repository API snapshot before and after the first publication."""
    # The web UI may record the selected branch rather than a literal SHA.
    # Require a fresh reference snapshot in that case; never trust a name alone.
    target = remote.get("target_commitish")
    if target_ref is not None:
        expected_ref = ("refs/heads/" if draft else "refs/tags/") + rel.TAG
        require(target_ref.get("ref") == expected_ref
                and target_ref.get("object", {}).get("type") == "commit"
                and target_ref["object"].get("sha") == commit, "wrong target reference or commit")
    require(remote.get("tag_name") == rel.TAG and remote.get("name") == f"Smart UI {rel.VERSION}"
            and remote.get("draft") is draft and remote.get("prerelease") is False
            and (target == commit or (target == rel.TAG and target_ref is not None)),
            "wrong draft or release target")
    notes = (folder / rel.NOTES_NAME).read_text(encoding="utf-8")
    require(str(remote.get("body")).replace("\r\n", "\n").rstrip("\n") == notes.rstrip("\n"),
            "release body differs from the validated notes")
    assets = remote.get("assets")
    require(isinstance(assets, list) and len(assets) == rel.ASSET_COUNT, "wrong remote asset count")
    local = {p.name: p for p in folder.iterdir()}
    require(len(local) == rel.ASSET_COUNT and set(local) == {a["name"] for a in assets},
            "duplicate, unknown or missing asset")
    for a in assets:
        path = local[a["name"]]
        require(a.get("state") == "uploaded" and a.get("size") == path.stat().st_size
                and a.get("digest") == "sha256:" + rel.digest(path),
                f"unconfirmed upload or SHA-256 mismatch: {path.name}")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("--commit", help="expected full SHA; must equal HEAD")
    parser.add_argument("--channel", choices=("stable", "prerelease"), default="stable")
    parser.add_argument("--run-id", type=int)
    parser.add_argument("--attempt", type=int)
    parser.add_argument("--require-archive", action="store_true")
    parser.add_argument("--remote", type=Path, help="GitHub release API snapshot")
    parser.add_argument("--target-ref", type=Path, help="GitHub branch (draft) or tag (published) reference snapshot")
    parser.add_argument("--published", action="store_true", help="expect published rather than draft")
    args = parser.parse_args()
    try:
        commit = rel.resolve_commit(args.commit)
        receipt = verify(args.folder, commit, args.channel, run=args.run_id,
                         attempt=args.attempt, require_archive=args.require_archive)
        require(args.remote or not (args.published or args.target_ref), "a release API snapshot is required")
        if args.remote:
            require(args.channel == "stable" and args.require_archive,
                    "remote checks require the complete stable bundle")
            require(receipt["origin"] == "local" or args.run_id is not None,
                    "specify the approved GitHub Actions run ID and attempt")
            target_ref = json.loads(args.target_ref.read_text(encoding="utf-8")) if args.target_ref else None
            verify_remote(args.folder, json.loads(args.remote.read_text(encoding="utf-8")),
                          commit, draft=not args.published, target_ref=target_ref)
    except (OSError, ValueError, TypeError, KeyError, AttributeError, subprocess.SubprocessError, zipfile.BadZipFile) as error:
        parser.exit(1, f"[FAIL] {error}\n")
    print(f"[OK] 4 UF2, 8 BIN; {args.channel}, {commit}; "
          f"{receipt.get('run_url', 'local validation')}")


if __name__ == "__main__":
    main()
