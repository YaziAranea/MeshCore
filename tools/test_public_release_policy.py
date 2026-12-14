#!/usr/bin/env python3
"""Guard the public release identity, complete board set and publication boundary."""

from pathlib import Path
import re
import unittest
from unittest.mock import patch

from package_smartui_release import (
    ARCHIVE_NAME, ASSET_COUNT, BOARD_NAMES, DISTRIBUTION, ESP_ENVS, ESP_PAIRS,
    FIRMWARE_NAMES, NOTES_NAME, NRF_ENVS, PUBLICATION, TAG, VERSION,
    firmware_metadata, input_files, validate_release_notes,
)


ROOT = Path(__file__).resolve().parents[1]


class PublicReleasePolicyTests(unittest.TestCase):
    def test_one_public_version_for_seven_boards_eight_profiles_and_twelve_images(self):
        self.assertEqual((VERSION, TAG), ("0.25", "smartui-0.25"))
        self.assertEqual(DISTRIBUTION, "public")
        self.assertEqual(PUBLICATION, {
            "draft": False, "prerelease": False, "make_latest": True,
            "repository": "YaziAranea/MeshCore", "visibility": "public",
        })
        self.assertEqual(len(NRF_ENVS) + len(ESP_ENVS), 8)
        self.assertEqual(len(set(BOARD_NAMES)), 7)
        self.assertEqual(len(set(FIRMWARE_NAMES)), 12)
        self.assertEqual(ASSET_COUNT, 20)
        from prune_superseded_helper_assets import TAG as cleanup_tag
        self.assertEqual(cleanup_tag, "smartui-0.16")
        self.assertNotEqual(cleanup_tag, TAG)
        self.assertTrue(all("_UI_0.25" in name for name in FIRMWARE_NAMES))
        self.assertEqual(ARCHIVE_NAME, "SmartUI_0.25_all-boards.zip")
        self.assertEqual(NOTES_NAME, "RELEASE_NOTES_SmartUI_0.25_RU.md")
        self.assertIn("Smart UI 0.25", (ROOT / NOTES_NAME).read_text(encoding="utf-8"))
        validate_release_notes((ROOT / NOTES_NAME).read_text(encoding="utf-8"))
        build_info = (ROOT / "src/helpers/SmartUiBuildInfo.h").read_text(encoding="utf-8")
        self.assertIn('#define SMARTUI_VERSION "0.25"', build_info)

    def test_public_title_and_firmware_spelling_require_exact_version(self):
        for title in ("# Smart UI 0.25 — release", "# SmartUI 0.25"):
            validate_release_notes(title)
        for title in ("", "Smart UI 0.11", "Smart UI 0.20", "Smart UI 0.21", "Smart UI 0.22", "SmartUI 0.250", "Smart UI 0.25.1",
                      "SmartUI 0.25 RELEASE_FINALIZATION"):
            with self.subTest(title=title), self.assertRaises(ValueError):
                validate_release_notes(title)

    def test_all_release_profiles_use_the_public_marker(self):
        for board in ("heltec_t096", "heltec_t114", "promicro", "heltec_v3",
                      "heltec_v4", "heltec_wireless_paper", "heltec_v4_r8"):
            with self.subTest(board=board):
                source = (ROOT / "variants" / board / "platformio.ini").read_text(encoding="utf-8")
                self.assertIn('SMARTUI_RELEASE_LABEL=\'"0.25"\'', source)
                self.assertIn("SmartUI 0.25", source)
                self.assertNotIn("SmartUI 0.06-test.2", source)
                self.assertNotIn("PRIVATE_RELAY", source)

    def test_read_only_draft_requires_explicit_public_target_and_all_checks(self):
        workflow = (ROOT / ".github/workflows/smartui-ci.yml").read_text(encoding="utf-8")
        publish = workflow.split("  verify-public-draft:", 1)[1]
        for guard in ("github.repository == 'YaziAranea/MeshCore'",
                      "github.event.repository.private == false",
                      "github.event_name == 'workflow_dispatch'",
                      "inputs.publish_experimental",
                      "github.ref == 'refs/heads/smartui-0.25'",
                      "Required public release gate", ".run_attempt == $attempt",
                      ".head_sha == $sha", "actions: read", "steps.candidate.outputs.run_id"):
            self.assertIn(guard, publish)
        self.assertIn('.full_name == "YaziAranea/MeshCore" and .private == false and .visibility == "public"', publish)
        self.assertEqual(publish.count("          check_public_target\n"), 2)
        self.assertIn('--require-archive --channel stable', publish)
        self.assertIn('--run-id "$CANDIDATE_RUN" --attempt "$CANDIDATE_ATTEMPT"', publish)
        self.assertIn('test -z "$refs"', publish)
        self.assertIn('.id == $run', publish)
        self.assertIn('.draft == true and .prerelease == false', publish)
        self.assertIn('contents: read', publish)
        self.assertNotIn('contents: write', workflow)
        self.assertGreaterEqual(publish.count('gh api '), 6)
        self.assertEqual(publish.count('gh api '), publish.count('gh api --method GET '))
        for action in ("--clobber", "gh release ", "pio run", "package_smartui_release.py",
                       "git/refs/tags/", "--force", "curl ", "gh auth ", "git push"):
            self.assertNotIn(action, publish)
        self.assertEqual(workflow.count("if: github.event_name != 'workflow_dispatch' || !inputs.publish_experimental"), 5)
        self.assertEqual(workflow.count(" -t clean"), 2)
        self.assertEqual(workflow.count("          cmp "), 3)
        self.assertIn("test_channel_persistence.py --littlefs", workflow)
        self.assertIn("test_t114_gpio_ownership.py", workflow)
        self.assertIn("test_release_evidence.py", workflow)
        for job in ("package-release", "build-display-compatibility", "native-tests", "ui-qa"):
            self.assertIn("- " + job, workflow.split("  release-gate:", 1)[1].split("  verify-public-draft:", 1)[0])
        for test in ("test_contact_persistence.py", "test_paper_shutdown_v007.py",
                     "test_release_source_guard.py", "test_public_release_policy.py",
                     "test_device_settings.py", "test_adc_calibration_service.py", "test_headless_runtime.py",
                     "test_periodic_agc_ui.py", "test_periodic_agc.py",
                     "test_agc_maintenance.py", "test_smartui_cli.py", "test_fem_prefs.py",
                     "test_companion_v118_prefs.py",
                     "test_sensor_telemetry_bounds.py",
                     "test_nrf52_safe_mount.py", "test_nrf52_flash_serialization.py",
                     "test_smartui_console_commands.py", "test_companion_cli_stack.py",
                     "test_optional_tone_pins.py", "test_optional_tone_runtime.py",
                     "test_notify_pin_transactions.py", "test_st7789_driver.py",
                     "test_ble_pin_page.py", "test_connection_ui_v005.py",
                     "test_smartui_developer_kit.py", "test_heltec_v4_r8_profile.py",
                     "test_prune_superseded_helper_assets.py"):
            self.assertIn("python tools/" + test, workflow)
        for profile in ("SmartUI_ProMicro_headless", "SmartUI_Paper_headless",
                        "Heltec_v3_repeater", "heltec_v4_room_server", "ProMicro_sensor"):
            self.assertIn("- " + profile, workflow)
        self.assertIn("node --test tools/usb-helper/test_ui.js", workflow)
        uf2_build = workflow.split("  build-uf2:", 1)[1].split("  validate-uf2:", 1)[0]
        self.assertIn('pio run -e "${{ matrix.environment }}"\n', uf2_build)
        self.assertNotIn('python tools/prune_superseded_helper_assets.py', publish)
        order = ('          verify_bundle\n', '          check_public_target\n', 'release_id="$(gh api',
                 'gh api --method GET "$api/releases/$release_id"',
                 'verify_bundle --remote "$snapshot" --target-ref "$target"')
        self.assertGreater(publish.rindex("          check_public_target\n"), publish.index(order[-1]))
        self.assertEqual(sorted(publish.index(s) for s in order), [publish.index(s) for s in order])
        self.assertIn("python -B -m unittest discover -s tools/smartui-cli/tests -v", workflow)
        for archived in ("python tools/test_smartui_api.py", "python tools/test_smartui_sync_api.py",
                         "discover -s tools/smartui-api/tests"):
            self.assertNotIn(archived, workflow)

    def test_companion_cli_claims_v14_with_permission_gated_remote_execution_without_c9(self):
        mesh = (ROOT / "examples/companion_radio/MyMesh.cpp").read_text(encoding="utf-8")
        header = (ROOT / "examples/companion_radio/MyMesh.h").read_text(encoding="utf-8")
        self.assertIn("#define FIRMWARE_VER_CODE 14", header)
        self.assertIn('vars.append("smartui_cli", "1")', mesh)
        self.assertNotIn('vars.append("smartui_api"', mesh)
        self.assertNotIn("handleSmartUiApiFrame(", mesh)
        self.assertIn("onCLICommandFrameRecv(", mesh)
        self.assertIn('vars.append("remote_cli", "1")', mesh)
        self.assertIn("isRemoteCLIAllowed()", mesh)
        package = (ROOT / "tools/package_smartui_release.py").read_text(encoding="utf-8")
        self.assertIn("cli_version=1", package)
        self.assertIn("companion_protocol_version=14, local_only=True", package)
        self.assertIn('"contact_permission_flag": 16', package)

    def test_display_free_source_profiles_keep_the_same_board_wiring(self):
        source = (ROOT / "platformio.smartui-headless.ini").read_text(encoding="utf-8")
        self.assertEqual(source.count("-D SMARTUI_HEADLESS=1"), 7)
        self.assertNotIn("-U DISPLAY_CLASS", source)
        self.assertNotIn("PRIVATE_RELAY", source)
        for profile in tuple(p for p in NRF_ENVS if p != "SmartUI_ProMicro_headless") + ESP_ENVS:
            self.assertIn("extends = env:" + profile, source)

    def test_public_headless_profile_and_faketec_radio_pin_contract(self):
        # FakeTec V4 retains V3 radio wiring; primary hardware links are recorded
        # in SUPPORTED_BOARDS_RU.md. Values here are physical nRF52840 pins.
        variant = (ROOT / "variants/promicro/variant.h").read_text(encoding="utf-8")
        pinmap = (ROOT / "variants/promicro/variant.cpp").read_text(encoding="utf-8")
        mapped = pinmap.split("g_ADigitalPinMap[] = {", 1)[1].split("};", 1)[0]
        pins = [int(value) for value in re.findall(r"^\s*(\d+),?\s*//", mapped, re.M)]
        expected = {"P_LORA_NSS": 45, "P_LORA_DIO_1": 10, "P_LORA_RESET": 9,
                    "P_LORA_BUSY": 29, "P_LORA_MISO": 2, "P_LORA_SCLK": 43,
                    "P_LORA_MOSI": 47, "SX126X_POWER_EN": 13,
                    "SX126X_RXEN": 17, "BATTERY_PIN": 31}
        for symbol, physical in expected.items():
            with self.subTest(symbol=symbol):
                match = re.search(r"^#define\s+" + symbol + r"\s+\((\d+)\)", variant, re.M)
                self.assertIsNotNone(match)
                self.assertEqual(pins[int(match.group(1))], physical)
        self.assertRegex(variant, r"SX126X_TXEN\s+\(-1\)")
        self.assertRegex(variant, r"SX126X_DIO2_AS_RF_SWITCH\s+true")
        self.assertRegex(variant, r"SX126X_DIO3_TCXO_VOLTAGE\s+\(1\.8f\)")
        source = (ROOT / "platformio.smartui-headless.ini").read_text(encoding="utf-8")
        profile = source.split("[env:SmartUI_ProMicro_headless]", 1)[1].split("[env:", 1)[0]
        self.assertIn("extends = env:ProMicro_ra62_companion_radio_ble", profile)
        self.assertIn("-D SMARTUI_HEADLESS=1", profile)
        self.assertNotIn("-UMESHCORE_UI_VERSION", profile)
        self.assertIn('build_unflags = -D MESHCORE_UI_VERSION=\'"ProMicro SmartUI 0.25"\'', profile)
        # Bare -D would remove both tuples in PlatformIO ProcessUnFlags.
        # The old value must match exactly and the replacement stays in flags.
        flags = profile.split("build_flags =", 1)[1]
        self.assertIn('MESHCORE_UI_VERSION=\'"ProMicro Headless SmartUI 0.25"\'', flags)
        parent = (ROOT / "variants/promicro/platformio.ini").read_text(encoding="utf-8")
        self.assertIn('-D MESHCORE_UI_VERSION=\'"ProMicro SmartUI 0.25"\'', parent)
        from validate_release_uf2 import EXPECTED
        name = "ProMicro_FakeTec_RA62_Headless_UI_0.25.uf2"
        self.assertEqual(EXPECTED[name], b"ProMicro Headless SmartUI 0.25")
        metadata = firmware_metadata(name, "0" * 40)
        self.assertEqual(metadata["environment"], "SmartUI_ProMicro_headless")
        self.assertEqual(metadata["board"], "ProMicro RA62")
        self.assertTrue(metadata["headless"])
        self.assertFalse(firmware_metadata("ProMicro_RA62_UI_0.25.uf2", "0" * 40)["headless"])
        workflow = (ROOT / ".github/workflows/smartui-ci.yml").read_text(encoding="utf-8")
        matrix = workflow.split("  build-uf2:", 1)[1].split("    steps:", 1)[0]
        self.assertEqual(matrix.count("          - board:"), 4)
        self.assertEqual(matrix.count("environment: SmartUI_ProMicro_headless"), 1)
        self.assertEqual(matrix.count("uf2_name: " + name), 1)

    def test_esp_profile_order_and_r8_identity_are_unambiguous(self):
        expected = (
            ("Heltec_v3_companion_radio_ble_smartui", "Heltec_V3_UI_0.25", "Heltec V3 OLED"),
            ("heltec_v4_3_companion_radio_ble_femon_smartui", "Heltec_V4.3_UI_0.25", "Heltec V4.3 OLED FEM ON"),
            ("Heltec_Wireless_Paper_companion_radio_ble_smartui_full", "Paper_UI_0.25", "Wireless Paper FULL"),
            ("heltec_v4_r8_companion_radio_ble_femon_smartui", "Heltec_V4_R8_UI_0.25", "Heltec V4 R8 OLED FEM ON"),
        )
        self.assertEqual(len(ESP_ENVS), len(ESP_PAIRS))
        self.assertEqual(len(BOARD_NAMES), len(NRF_ENVS) + len(ESP_ENVS))
        self.assertEqual(tuple(zip(ESP_ENVS, (pair.stem for pair in ESP_PAIRS), BOARD_NAMES[len(NRF_ENVS):])), expected)
        self.assertEqual(len({pair.marker for pair in ESP_PAIRS}), 4)
        workflow = (ROOT / ".github/workflows/smartui-ci.yml").read_text(encoding="utf-8")
        matrix = workflow.split("  build-esp32:", 1)[1].split("    steps:", 1)[0]
        self.assertEqual(matrix.count("          - board:"), 4)
        for environment, stem, board in expected:
            self.assertEqual(matrix.count("environment: " + environment + "\n"), 1)
            self.assertEqual(matrix.count("stem: " + stem + "\n"), 1)
            for suffix in ("-merged.bin", "-update.bin"):
                metadata = firmware_metadata(stem + suffix, "0" * 40)
                self.assertEqual((metadata["environment"], metadata["board"]), (environment, board))

    def test_incomplete_environment_mapping_cannot_silently_truncate_zip(self):
        with patch("package_smartui_release.ESP_ENVS", ESP_ENVS[:-1]):
            with self.assertRaisesRegex(ValueError, "release profile mappings"):
                input_files(Path("unused-build-directory"))


if __name__ == "__main__":
    unittest.main()
