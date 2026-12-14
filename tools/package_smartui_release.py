#!/usr/bin/env python3
"""Validate and package one exact-source, seven-board SmartUI release.

Reads PlatformIO outputs or the release-named CI firmware directory. Does not
build, flash, upload, move a tag, or overwrite an existing output directory.
All ESP32 merged images contain validated formatted-empty clean-install SPIFFS.
Application-only update images contain no filesystem bytes and preserve state.
"""

from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import os
import json
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

import validate_release_esp32 as esp32
import validate_release_fresh_spiffs as fresh_spiffs
import validate_release_uf2 as uf2
import validate_release_v3 as v3
import package_usb_helper as usb_helper
import package_smartui_developer_kit as developer_kit
from smartui_source_guard import build_override_reason, checkout_root


ROOT = Path(__file__).resolve().parents[1]
VERSION = "0.25"
TAG = "smartui-0.25"
NOTES_NAME = "RELEASE_NOTES_SmartUI_0.25_RU.md"
ARCHIVE_NAME = "SmartUI_0.25_all-boards.zip"
MANIFEST_NAME = "RELEASE-MANIFEST.json"
ASSET_COUNT = 20
DISTRIBUTION = "public"
PUBLICATION = {
    "draft": False, "prerelease": False, "make_latest": True,
    "repository": "YaziAranea/MeshCore", "visibility": "public",
}
NRF_ENVS = (
    "Heltec_t096_companion_radio_ble_femon",
    "Heltec_t114_companion_radio_ble",
    "ProMicro_ra62_companion_radio_ble",
    "SmartUI_ProMicro_headless",
)
ESP_ENVS = (
    "Heltec_v3_companion_radio_ble_smartui",
    "heltec_v4_3_companion_radio_ble_femon_smartui",
    "Heltec_Wireless_Paper_companion_radio_ble_smartui_full",
    "heltec_v4_r8_companion_radio_ble_femon_smartui",
)
ESP_PAIRS = (v3.PAIR, *esp32.EXPECTED)
BOARD_NAMES = ("T096 FEM ON", "T114", "ProMicro RA62", "ProMicro RA62",
               "Heltec V3 OLED", "Heltec V4.3 OLED FEM ON", "Wireless Paper FULL",
               "Heltec V4 R8 OLED FEM ON")
FIRMWARE_NAMES = tuple(uf2.EXPECTED) + tuple(
    pair.stem + suffix for pair in ESP_PAIRS
    for suffix in ("-merged.bin", "-update.bin")
)


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def require(condition: bool, message: str) -> None:
    if not condition:
        raise ValueError(message)


def validate_release_notes(text: str) -> None:
    require(bool(text.strip()) and "RELEASE_FINALIZATION" not in text,
            "release notes are unfinished")
    # The public title is "Smart UI"; embedded firmware markers use "SmartUI".
    # Accept both spellings, while rejecting longer/different version numbers.
    require(re.search(rf"\bSmart ?UI {re.escape(VERSION)}(?![\d.])", text) is not None,
            "release notes must identify this exact release version")


def require_clean_checkout(root: Path = ROOT) -> None:
    root = checkout_root(root)
    override = build_override_reason(root)
    require(override is None, "refusing exact-source packaging with " + (override or ""))
    untracked = subprocess.check_output(
        ["git", "ls-files", "--others", "--exclude-standard"], cwd=root)
    require(not untracked.strip(), "refusing exact-source packaging with untracked files")
    # Some inherited blobs still contain CRLF despite the newer eol=lf
    # attributes. A pristine Linux checkout consequently reports them dirty:
    # the clean filter normalizes the worktree before comparing it to HEAD.
    # Accept that false positive only when the ORIGINAL bytes and mode match
    # HEAD exactly. Do not ignore whitespace, normalize contents, or waive
    # real source changes merely because a build artifact already exists.
    result = subprocess.run(
        ["git", "diff", "--raw", "--no-renames", "--no-abbrev", "-z", "HEAD", "--"],
        cwd=root, capture_output=True, check=True,
    )
    entries = result.stdout.split(b"\0")
    require(entries[-1] == b"" and (len(entries) - 1) % 2 == 0,
            "unexpected Git raw diff format")
    for index in range(0, len(entries) - 1, 2):
        fields = entries[index].split()
        relative = entries[index + 1].decode("utf-8")
        error = f"refusing exact-source packaging from a dirty tracked checkout: {relative}"
        require(len(fields) == 5 and fields[0].startswith(b":"), error)
        old_mode, new_mode = fields[0][1:], fields[1]
        path = root / relative
        require(old_mode == new_mode and old_mode in {b"100644", b"100755"}
                and path.is_file() and not path.is_symlink(), error)
        original = subprocess.run(["git", "show", "HEAD:" + relative], cwd=root,
                                  capture_output=True, check=True).stdout
        require(path.read_bytes() == original, error)


def resolve_commit(explicit: str | None = None) -> str:
    result = subprocess.run(["git", "rev-parse", "HEAD"], cwd=ROOT,
                            capture_output=True, text=True, check=True)
    commit = result.stdout.strip()
    require(re.fullmatch(r"[0-9a-f]{40}", commit) is not None, "invalid checkout commit")
    require(explicit is None or explicit == commit,
            "requested source commit differs from the checked-out HEAD")
    require_clean_checkout()
    return commit


def input_files(build_dir: Path, firmware_dir: Path | None = None) -> list[tuple[Path, str]]:
    require(len(NRF_ENVS) == len(uf2.EXPECTED) == 4
            and len(ESP_ENVS) == len(ESP_PAIRS) == 4
            and len(BOARD_NAMES) == 8,
            "release profile mappings must contain exactly four nRF and four ESP32 profiles")
    if firmware_dir is not None:
        require(firmware_dir.is_dir(), f"firmware directory missing: {firmware_dir}")
        actual = {p.name for p in firmware_dir.iterdir() if p.suffix in {".uf2", ".bin"}}
        require(actual == set(FIRMWARE_NAMES), "firmware directory must contain exactly the twelve release images")
        files = [(firmware_dir / name, name) for name in FIRMWARE_NAMES]
    else:
        files = [(build_dir / env / "firmware.uf2", name)
                 for env, name in zip(NRF_ENVS, uf2.EXPECTED)]
        for env, pair in zip(ESP_ENVS, ESP_PAIRS):
            files.extend((
                (build_dir / env / "firmware-merged.bin", pair.stem + "-merged.bin"),
                (build_dir / env / "firmware.bin", pair.stem + "-update.bin"),
            ))
    require(len(files) == 12 and {name for _, name in files} == set(FIRMWARE_NAMES),
            "seven-board release contract must contain exactly twelve firmware images")
    for source, _ in files:
        require(source.is_file() and not source.is_symlink() and source.stat().st_size > 0,
                f"regular nonempty build artifact missing: {source}")
    return files


def firmware_metadata(name: str, commit: str) -> dict:
    if name.endswith(".uf2"):
        index = tuple(uf2.EXPECTED).index(name)
        return {"board": BOARD_NAMES[index], "environment": NRF_ENVS[index],
                "source_commit": commit, "image_kind": "nrf52840-uf2-bootloader",
                "flash_offset": None, "headless": NRF_ENVS[index] == "SmartUI_ProMicro_headless"}
    index = next(i for i, pair in enumerate(ESP_PAIRS) if name.startswith(pair.stem + "-"))
    fresh = name.endswith("-merged.bin")
    if index == 0:
        recovery_layout = (0x670000, 0x180000)
        recovery_hash = v3.factory_spiffs_sha256()
    else:
        recovery_pair = ESP_PAIRS[index]
        recovery_layout = fresh_spiffs.LAYOUTS[recovery_pair.stem]
        recovery_hash = fresh_spiffs.FACTORY_SPIFFS_SHA256[recovery_pair.stem]
    storage = {
        "contains_formatted_empty_spiffs": fresh,
        "prepared_clean_install_storage": fresh,
        "preserves_existing_filesystem": not fresh,
        "v3_fs2_recovery": index == 0,
        "safe_factory_empty_native_recovery": True,
        "factory_spiffs_layout": {
            "offset": f"0x{recovery_layout[0]:X}",
            "size": f"0x{recovery_layout[1]:X}",
        },
        "factory_spiffs_sha256": recovery_hash,
        "hardware_storage_success_confirmed": False,
    }
    if index == 0:
        storage["warning"] = (
            "Fresh merged overwrites identity/settings even without Erase; clean installation only."
            if fresh else
            "App-only update preserves FS; FS2 may initialize exact-known-empty FS or run a confirmed user reset."
        )
    else:
        storage["warning"] = (
            "Fresh merged contains canonical empty SPIFFS and overwrites identity/settings; clean installation only."
            if fresh else
            "App-only update preserves existing SPIFFS identity/settings; never flash it at 0x00000."
        )
    return {"board": BOARD_NAMES[index + len(NRF_ENVS)], "environment": ESP_ENVS[index],
            "source_commit": commit,
            "image_kind": "esp32-fresh-install-merged" if fresh else "esp32-application-update",
            "flash_offset": "0x00000" if fresh else "0x10000", "storage": storage}


def record(path: Path, **metadata) -> dict:
    return {"name": path.name, "bytes": path.stat().st_size, "sha256": digest(path), **metadata}


def validate_stage(stage: Path, *, mkspiffs: Path | None = None,
                   sdkconfig: Path | None = None) -> None:
    for name, marker in uf2.EXPECTED.items():
        uf2.validate(stage / name, marker)
    for pair in esp32.EXPECTED:
        esp32.validate_pair(stage, pair)
        fresh_spiffs.validate_prepared_pair(
            stage, pair, mkspiffs=mkspiffs, sdkconfig=sdkconfig)
    v3.validate_v3_pair(stage, mkspiffs=mkspiffs, sdkconfig=sdkconfig)


def publication_for(channel: str) -> dict:
    require(channel in ("stable", "prerelease"), "expected stable or prerelease")
    return {**PUBLICATION, "prerelease": channel == "prerelease",
            "make_latest": channel == "stable"}


def source_epoch(commit: str) -> int:
    require(re.fullmatch(r"[0-9a-f]{40}", commit) is not None, "invalid source commit")
    raw = subprocess.check_output(["git", "show", "-s", "--format=%ct", commit],
                                  cwd=ROOT, text=True).strip()
    require(raw.isdecimal() and int(raw) > 0, "invalid source date")
    return int(raw)


def build_evidence(commit: str, epoch: int, environ: dict) -> dict:
    # Only checks completed here are reported. The separate publication gate
    # inspects the final outcome of the run, never a claim made by this job.
    result = {
        "origin": "local", "source_commit": commit, "source_date_epoch": epoch,
        "validation": {"uf2": 4, "esp32_pairs": 4, "prepared_spiffs": 4,
                       "source_and_build_clock": 12, "hardware_tested": False},
    }
    if environ.get("GITHUB_ACTIONS") == "true":
        repo = environ.get("GITHUB_REPOSITORY", "")
        run = environ.get("GITHUB_RUN_ID", "")
        attempt = environ.get("GITHUB_RUN_ATTEMPT", "")
        require(environ.get("GITHUB_SHA") == commit and
                re.fullmatch(r"[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+", repo) is not None and
                re.fullmatch(r"[1-9][0-9]*", run) is not None and
                re.fullmatch(r"[1-9][0-9]*", attempt) is not None,
                "invalid GitHub Actions build context")
        result.update(origin="github-actions", repository=repo, run_id=int(run), attempt=int(attempt),
                      run_url=f"https://github.com/{repo}/actions/runs/{run}/attempts/{attempt}")
    return result


def build_clock(epoch: int) -> bytes:
    # Match GCC's locale-independent __DATE__/__TIME__, including the leading
    # space for single-digit days. This string survives linking in all profiles.
    dt = datetime.fromtimestamp(epoch, tz=timezone.utc)
    month = "Jan Feb Mar Apr May Jun Jul Aug Sep Oct Nov Dec".split()[dt.month - 1]
    return f'"{month} {dt.day:2} {dt.year:04}" "{dt:%H:%M:%S}"'.encode("ascii")


def validate_source_identity(path: Path, commit: str, *, epoch: int | None = None) -> None:
    raw = path.read_bytes()
    if path.suffix == ".uf2":
        # Structure and contiguous ordering were checked by validate_stage.
        raw = b"".join(raw[index + 32:index + 288]
                       for index in range(0, len(raw), 512))
    expected = b"SmartUI-source:" + commit[:8].encode("ascii") + b"\0"
    markers = re.findall(rb"SmartUI-source:[^\x00]{1,64}\x00", raw)
    require(markers and set(markers) == {expected},
            f"embedded build identity is stale, dirty or missing: {path.name}")
    if epoch is not None:
        clocks = re.findall(rb'RadioLib Info\nVersion:  "[^"\r\n]+"\r\n'
                            rb'Platform: "[^"\r\n]+"\r\n([^\0]+)\0', raw)
        require(clocks == [build_clock(epoch)], f"missing or stale RadioLib build date: {path.name}")


def verify_archive(archive: Path, paths: list[Path]) -> None:
    expected = {p.name: p for p in paths}
    with zipfile.ZipFile(archive) as zipped:
        names = zipped.namelist()
        require(len(names) == len(set(names)) and set(names) == set(expected),
                "ZIP entries differ from the exact seven-board release payloads")
        require(zipped.testzip() is None, "ZIP CRC failure")
        for name, path in expected.items():
            raw = zipped.read(name)
            require(len(raw) == path.stat().st_size and hashlib.sha256(raw).hexdigest() == digest(path),
                    f"ZIP payload mismatch: {name}")


def package_release(output: Path, files: list[tuple[Path, str]], notes: Path, commit: str,
                    *, mkspiffs: Path | None = None, sdkconfig: Path | None = None,
                    channel: str = "stable") -> dict:
    policy = publication_for(channel)
    epoch = source_epoch(commit)
    evidence = build_evidence(commit, epoch, os.environ)
    output = output.resolve()
    require(not output.exists(), f"refusing to overwrite existing release directory: {output}")
    require(re.fullmatch(r"[0-9a-f]{40}", commit) is not None, "source commit must be a full lowercase SHA")
    require(notes.is_file() and not notes.is_symlink(), f"release notes missing: {notes}")
    text = notes.read_text(encoding="utf-8-sig")
    validate_release_notes(text)
    require(len(files) == 12 and {name for _, name in files} == set(FIRMWARE_NAMES),
            "packaging requires the exact twelve-image seven-board set")
    with tempfile.TemporaryDirectory(prefix="smartui-seven-board-release-") as folder:
        stage = Path(folder)
        for source, name in files:
            require(source.is_file() and not source.is_symlink(), f"regular artifact missing: {source}")
            shutil.copy2(source, stage / name)
        validate_stage(stage, mkspiffs=mkspiffs, sdkconfig=sdkconfig)
        for name in FIRMWARE_NAMES:
            validate_source_identity(stage / name, commit, epoch=epoch)
        shutil.copy2(notes, stage / NOTES_NAME)
        usb_helper.package(stage)
        require(developer_kit.VERSION == VERSION, "developer kit version differs from firmware")
        kit_path = developer_kit.package(stage, commit)
        for suffix, name in ((".uf2", "SHA256SUMS.txt"), (".bin", "SHA256SUMS-ESP32.txt")):
            rows = [f"{digest(path)}  {path.name}" for path in sorted(stage.glob("*" + suffix))]
            (stage / name).write_text("\n".join(rows) + "\n", encoding="ascii", newline="\n")
        payloads = sorted(stage.iterdir())
        manifest = {
            "schema_version": 2, "version": VERSION, "tag": TAG, "commit": commit,
            "distribution": DISTRIBUTION,
            "meshcore_core_version": "1.19.0",
            "meshcore_core_commit": "a2921870ce519bc05db29e1a8aa6d717ba19624c",
            "powersaving_upstream_commit": "a27e78e4da1389055b6dd16ce473112d25c8a5cd",
            "embedded_source_identity_verified": True,
            "experimental": policy["prerelease"], "board_count": 7, "profile_count": 8, "firmware_count": 12,
            "asset_count": ASSET_COUNT,
            "channel": channel, "publication": policy, "build": evidence,
            "usb_helper": record(stage / usb_helper.HTML_NAME, version=usb_helper.VERSION),
            "release_notes": record(stage / NOTES_NAME, source_commit=commit),
            "remote_cli": {"transport": "mesh-text", "request_text_type": 3,
                           "response_text_type": 1, "contact_permission_flag": 16,
                           "max_command_bytes": 156, "max_reply_bytes": 156,
                           "replay_protection_scope": "current-boot"},
            "developer_kit": record(kit_path, source_commit=commit, cli_version=1,
                                    transport="companion-cli",
                                    companion_protocol_version=14, local_only=True),
            "firmware": [record(stage / name, **firmware_metadata(name, commit))
                         for name in sorted(FIRMWARE_NAMES)],
            "files": [record(path) for path in payloads],
        }
        manifest_path = stage / MANIFEST_NAME
        manifest_path.write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + "\n",
                                 encoding="utf-8", newline="\n")
        archive_payloads = sorted(payloads + [manifest_path])
        archive = stage / ARCHIVE_NAME
        with zipfile.ZipFile(archive, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=9) as zipped:
            for path in archive_payloads:
                info = zipfile.ZipInfo(path.name, date_time=(1980, 1, 1, 0, 0, 0))
                info.compress_type = zipfile.ZIP_DEFLATED
                info.external_attr = 0o100644 << 16
                zipped.writestr(info, path.read_bytes(), compresslevel=9)
        verify_archive(archive, archive_payloads)
        require(len(list(stage.iterdir())) == ASSET_COUNT,
                "release must contain exactly twenty assets")
        shutil.copytree(stage, output)
    return {"directory": str(output), "tag": TAG, "commit": commit,
            "assets": [record(path) for path in sorted(output.iterdir())]}


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new release directory (must not exist)")
    parser.add_argument("--channel", choices=("stable", "prerelease"), default="stable",
                        help="intended publication; neither option publishes anything")
    parser.add_argument("--build-dir", type=Path, default=ROOT / ".pio/build")
    parser.add_argument("--firmware-dir", type=Path, help="CI directory with exactly twelve release-named images")
    parser.add_argument("--commit", help="must equal the clean checkout's full HEAD SHA")
    parser.add_argument("--mkspiffs", type=Path, help="pinned PlatformIO mkspiffs used by the V3 build")
    parser.add_argument("--sdkconfig", type=Path, help="ESP32-S3 Arduino SDK configuration from the V3 build")
    args = parser.parse_args()
    try:
        commit = resolve_commit(args.commit)
        files = input_files(args.build_dir, args.firmware_dir)
        result = package_release(args.output, files, ROOT / NOTES_NAME, commit,
                                 mkspiffs=args.mkspiffs, sdkconfig=args.sdkconfig, channel=args.channel)
    except (OSError, ValueError, subprocess.SubprocessError) as error:
        parser.exit(1, f"[FAIL] {error}\n")
    print(json.dumps(result, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
