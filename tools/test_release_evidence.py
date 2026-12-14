#!/usr/bin/env python3
"""Release packaging and readback only. Fake inputs never stand in for image validation."""
import copy
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

import package_smartui_release as rel
import verify_smartui_release as check


SHA = "12345678" + "a" * 32
EPOCH = 1700000000
ACTIONS = {"GITHUB_ACTIONS": "true", "GITHUB_SHA": SHA,
           "GITHUB_REPOSITORY": rel.PUBLICATION["repository"],
           "GITHUB_RUN_ID": "42", "GITHUB_RUN_ATTEMPT": "2"}


class ReleaseEvidenceTests(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)

    def test_channel_and_attempt_are_explicit(self):
        self.assertEqual(rel.publication_for("stable"), rel.PUBLICATION)
        self.assertEqual(rel.publication_for("prerelease"), {
            **rel.PUBLICATION, "prerelease": True, "make_latest": False})
        with self.assertRaises(ValueError):
            rel.publication_for("other")
        for key, value in (("GITHUB_SHA", "a" * 40), ("GITHUB_RUN_ID", "0"),
                           ("GITHUB_RUN_ATTEMPT", ""), ("GITHUB_REPOSITORY", "")):
            with self.subTest(key=key), self.assertRaises(ValueError):
                rel.build_evidence(SHA, EPOCH, {**ACTIONS, key: value})
        self.assertEqual(rel.build_evidence(SHA, EPOCH, {})["origin"], "local")

    def test_pinned_clock_and_old_image_rejection(self):
        self.assertEqual(rel.build_clock(0), b'"Jan  1 1970" "00:00:00"')
        image = self.root / "sample.bin"
        marker = b'SmartUI-source:12345678\0RadioLib Info\nVersion:  "7.8.1.0"\r\nPlatform: "test"\r\n'
        image.write_bytes(marker + rel.build_clock(EPOCH) + b"\0")
        rel.validate_source_identity(image, SHA, epoch=EPOCH)
        with self.assertRaisesRegex(ValueError, "RadioLib"):
            rel.validate_source_identity(image, SHA, epoch=EPOCH + 300)
        image.write_bytes(marker)
        with self.assertRaisesRegex(ValueError, "RadioLib"):
            rel.validate_source_identity(image, SHA, epoch=EPOCH)

    def test_fail_closed_on_every_missing_duplicate_or_malformed_list(self):
        for name in rel.FIRMWARE_NAMES:
            (self.root / name).write_bytes(name.encode())
        for suffix, filename in ((".uf2", "SHA256SUMS.txt"), (".bin", "SHA256SUMS-ESP32.txt")):
            rows = [f"{rel.digest(p)}  {p.name}\n" for p in sorted(self.root.glob("*" + suffix))]
            (self.root / filename).write_text("".join(rows), encoding="ascii")
        check.verify_checksums(self.root)
        for filename in ("SHA256SUMS.txt", "SHA256SUMS-ESP32.txt"):
            table = self.root / filename
            rows = table.read_text(encoding="ascii").splitlines(keepends=True)
            table.unlink()
            with self.assertRaises(OSError):
                check.verify_checksums(self.root)
            for variant in ([], ["invalid\n"], rows[:-1], rows + rows[:1],
                            [rows[1], *rows[1:]], ["invalid\n", *rows[1:]],
                            [rows[0].replace("  ", "  ../"), *rows[1:]]):
                table.write_text("".join(variant), encoding="ascii")
                with self.subTest(filename=filename, rows=len(variant)), self.assertRaises(ValueError):
                    check.verify_checksums(self.root)
            table.write_text("".join(rows), encoding="ascii")
        for name in rel.FIRMWARE_NAMES:
            path = self.root / name
            path.unlink()
            with self.subTest(missing=name), self.assertRaises(ValueError):
                check.verify_checksums(self.root)
            path.write_bytes(b"x")
            with self.subTest(corrupt=name), self.assertRaises(ValueError):
                check.verify_checksums(self.root)
            path.write_bytes(name.encode())
        check.verify_checksums(self.root)

    def test_prerelease_roundtrip_and_remote_digests(self):
        files = []
        for name in rel.FIRMWARE_NAMES:
            p = self.root / name
            data = (b'SmartUI-source:12345678\0RadioLib Info\nVersion:  "7.8.1.0"\r\n'
                    b'Platform: "test"\r\n' + rel.build_clock(EPOCH) + b"\0")
            p.write_bytes(b"\0" * 32 + data.ljust(256, b"\xff") + b"\0" * 224
                          if name.endswith(".uf2") else data)
            files.append((p, name))
        folder = self.root / "bundle"
        with patch.object(rel, "source_epoch", return_value=EPOCH), patch.dict(rel.os.environ, ACTIONS):
            # Structure and filesystems are verified by the real downstream
            # matrix. Here the content after that check is intentionally tiny.
            with patch.object(rel, "validate_stage") as image_validation:
                rel.package_release(folder, files, rel.ROOT / rel.NOTES_NAME, SHA, channel="prerelease")
                image_validation.assert_called_once()
            proof = check.verify(folder, SHA, "prerelease", run=42, attempt=2, require_archive=True)
            self.assertEqual(proof["run_id"], 42)
            manifest = json.loads((folder / rel.MANIFEST_NAME).read_text(encoding="utf-8"))
            self.assertTrue(manifest["experimental"])
            self.assertFalse(manifest["publication"]["make_latest"])
            for channel, run, attempt in (("stable", 42, 2), ("prerelease", 42, 1), ("prerelease", 43, 2)):
                with self.assertRaises(ValueError):
                    check.verify(folder, SHA, channel, run=run, attempt=attempt)

            # This synthetic API snapshot exercises upload integrity, separately
            # from the stable-only candidate gate above.
            remote = {"name": f"Smart UI {rel.VERSION}", "tag_name": rel.TAG, "target_commitish": SHA,
                      "draft": True, "prerelease": False, "body": (folder / rel.NOTES_NAME).read_text(encoding="utf-8"),
                      "assets": [{"name": p.name, "size": p.stat().st_size, "state": "uploaded",
                                  "digest": "sha256:" + rel.digest(p)} for p in sorted(folder.iterdir())]}
            check.verify_remote(folder, remote, SHA, draft=True)
            on_branch = {**remote, "target_commitish": rel.TAG}
            branch = {"ref": "refs/heads/" + rel.TAG, "object": {"type": "commit", "sha": SHA}}
            tag = {**branch, "ref": "refs/tags/" + rel.TAG}
            check.verify_remote(folder, on_branch, SHA, draft=True, target_ref=branch)
            check.verify_remote(folder, {**on_branch, "draft": False}, SHA, draft=False, target_ref=tag)
            for wrong in (None, tag, {**branch, "object": {"type": "commit", "sha": "b" * 40}},
                          {**branch, "ref": "refs/heads/smartui-0.23"}):
                with self.assertRaises(ValueError):
                    check.verify_remote(folder, on_branch, SHA, draft=True, target_ref=wrong)
            for field, value in (("digest", None), ("digest", "sha256:" + "0" * 64),
                                 ("size", 0), ("state", "new"), ("name", remote["assets"][1]["name"])):
                bad = copy.deepcopy(remote)
                bad["assets"][0][field] = value
                with self.subTest(field=field), self.assertRaises(ValueError):
                    check.verify_remote(folder, bad, SHA, draft=True)
            for key, val in (("draft", False), ("target_commitish", "a" * 40),
                             ("body", "edited"), ("assets", remote["assets"][:-1])):
                with self.subTest(field=key), self.assertRaises(ValueError):
                    check.verify_remote(folder, {**remote, key: val}, SHA, draft=True)
            (folder / rel.ARCHIVE_NAME).unlink()
            check.verify(folder, SHA, "prerelease")
            with self.assertRaises(ValueError):
                check.verify(folder, SHA, "prerelease", require_archive=True)
            (folder / rel.NOTES_NAME).write_text("other notes", encoding="utf-8")
            with self.assertRaises(ValueError):
                check.verify(folder, SHA, "prerelease")


if __name__ == "__main__":
    unittest.main()
