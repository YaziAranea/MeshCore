# -*- coding: utf-8 -*-
"""Static contract for the five-board SmartUI 2.1 beta profile.

The assertions below intentionally describe behaviour and recovery boundaries,
not one historical spelling of an implementation.  Native tests exercise the
small policy helpers; this audit connects those helpers to the actual firmware
entry points and to every published display profile.
"""

from __future__ import annotations

import re
from dataclasses import dataclass
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]


def read(relative: str) -> str:
    return (ROOT / relative).read_text(encoding="utf-8")


def has_all(text: str, values: tuple[str, ...]) -> bool:
    return all(value in text for value in values)


def without_if_zero(text: str) -> str:
    previous = None
    while previous != text:
        previous = text
        text = re.sub(r"(?ms)^\s*#if\s+0\s*$.*?^\s*#endif\s*$", "", text)
    return text


def parse_ini_sections(text: str) -> dict[str, str]:
    matches = list(re.finditer(r"(?m)^\[([^]]+)\]\s*$", text))
    sections: dict[str, str] = {}
    for index, match in enumerate(matches):
        end = matches[index + 1].start() if index + 1 < len(matches) else len(text)
        sections[match.group(1)] = text[match.end():end]
    return sections


def effective_ini_section(text: str, section: str) -> str:
    sections = parse_ini_sections(text)
    seen: set[str] = set()

    def collect(name: str) -> str:
        if name in seen:
            return ""
        seen.add(name)
        block = sections.get(name, "")
        parent_match = re.search(r"(?m)^extends\s*=\s*([^\r\n]+)", block)
        inherited = ""
        if parent_match:
            for parent in re.split(r"\s*,\s*|\s+", parent_match.group(1).strip()):
                if not parent:
                    continue
                candidate = parent if parent in sections else f"env:{parent}"
                inherited += collect(candidate)
        return inherited + "\n" + block

    return collect(section)


def between(text: str, start: str, end: str) -> str:
    left = text.find(start)
    right = text.find(end, left + len(start)) if left >= 0 else -1
    return text[left:right] if left >= 0 and right >= 0 else ""


@dataclass
class Result:
    label: str
    ok: bool
    detail: str


results: list[Result] = []


def check(label: str, condition: bool, detail: str) -> None:
    results.append(Result(label, bool(condition), detail))


uitask = read("src/helpers/ui/companion-new/UITask.cpp")
uitask_h = read("src/helpers/ui/companion-new/UITask.h")
uitask_live = without_if_zero(uitask)
abstract_ui = read("src/helpers/ui/AbstractUITask.h")
mymesh = read("examples/companion_radio/MyMesh.cpp")
mymesh_h = read("examples/companion_radio/MyMesh.h")
meshcore_h = read("src/MeshCore.h")
nodeprefs = read("src/helpers/CompanionNodePrefs.h")
datastore = read("examples/companion_radio/DataStore.cpp")
battery_policy = read("src/helpers/ui/companion-new/BatteryShutdownPolicy.h")
battery_display_cache = read("src/helpers/ui/companion-new/BatteryDisplayCache.h")
battery_display_tests = read("test/test_battery_display_cache/test_battery_display_cache.cpp")
clock_uptime = read("src/helpers/ui/companion-new/ClockUptime.h")
ui_timing = read("src/helpers/ui/companion-new/UiTiming.h")
adc_ui_policy = read("src/helpers/ui/companion-new/AdcCalibrationUi.h")
adc_calibration = read("src/helpers/AdcCalibration.h")
config_serializer = read("src/helpers/ConfigSerializer.cpp") + read("src/helpers/ConfigSerializer.h")
identity_store = read("src/helpers/IdentityStore.cpp") + read("src/helpers/IdentityStore.h")
storage_transaction = read("src/helpers/StorageTransaction.h")
main_source = read("examples/companion_radio/main.cpp")
rtc_sources = (
    meshcore_h
    + read("src/helpers/RTCClockQuality.h")
    + read("src/helpers/ArduinoHelpers.h")
    + read("src/helpers/ESP32Board.h")
    + read("src/helpers/AutoDiscoverRTCClock.h")
    + read("src/helpers/AutoDiscoverRTCClock.cpp")
    + read("src/helpers/BaseChatMesh.cpp")
)
frame_validation = read("examples/companion_radio/CompanionFrameValidation.h")
cli_header = read("examples/companion_radio/SmartUiCli.h")
cli_router = read("examples/companion_radio/SmartUiCli.cpp")
channel_busy_policy = read("examples/companion_radio/ChannelBusyPolicy.h")
native_policy_tests = (
    read("test/test_ui_runtime_policy/test_ui_runtime_policy.cpp")
    + read("test/test_battery_shutdown_policy/test_battery_shutdown_policy.cpp")
    + read("test/test_storage_transaction/test_storage_transaction.cpp")
    + read("test/test_config_serializer/test_config_serializer.cpp")
    + read("test/test_companion_frame_validation/test_companion_frame_validation.cpp")
    + read("test/test_contact_time_bootstrap/test_contact_time_bootstrap.cpp")
)
simulator = read("tools/simulate_smartui_ps17_qa.py")
oled_simulator = read("tools/simulate_v4_3_oled_qa.py")
adc_boards = {
    "T096": read("variants/heltec_t096/T096Board.cpp"),
    "T114": read("variants/heltec_t114/T114Board.h"),
    "ProMicro": read("variants/promicro/PromicroBoard.h"),
    "V4.3 OLED": read("variants/heltec_v4/HeltecV4Board.h") + read("variants/heltec_v4/HeltecV4Board.cpp"),
    "Wireless Paper": read("variants/heltec_v3/HeltecV3Board.h"),
}
e213 = read("src/helpers/ui/E213Display.h") + read("src/helpers/ui/E213Display.cpp")
wireless_simulator = read("tools/simulate_wireless_paper_ps17_qa.py")

config_sources = {
    "T096": read("variants/heltec_t096/platformio.ini"),
    "T114": read("variants/heltec_t114/platformio.ini"),
    "ProMicro": read("variants/promicro/platformio.ini"),
    "V4.3 OLED": read("variants/heltec_v4/platformio.ini"),
    "Wireless Paper FULL": read("variants/heltec_wireless_paper/platformio.ini"),
}

target_sections = {
    "T096": "env:Heltec_t096_companion_radio_ble_femon",
    "T114": "env:Heltec_t114_companion_radio_ble",
    "ProMicro": "env:ProMicro_ra62_companion_radio_ble",
    "V4.3 OLED": "env:heltec_v4_3_companion_radio_ble_femon_smartui",
    "Wireless Paper FULL": "env:Heltec_Wireless_Paper_companion_radio_ble_smartui_full",
}

effective = {
    name: effective_ini_section(config_sources[name], target_sections[name])
    for name in target_sections
}

for name, block in effective.items():
    check(
        f"{name}: manual stable BLE PIN page enabled",
        "UI_BLE_PIN_PAGE=1" in block and "BLE_PIN_PERSIST_RANDOM=1" in block,
        "every published display profile must expose a passkey that survives ordinary reboots",
    )

check(
    "All published profiles hide the duplicate legacy FIRST page",
    all("UI_HIDE_FIRST_PAGE=1" in block for block in effective.values()),
    "the dedicated BLE PIN page must be the only pairing page in the home carousel",
)

home_constructor_block = between(uitask, "HomeScreen(UITask*", "void resetToFirstPage()")
check(
    "BLE PIN page is manual and never replaces boot or Wireless Paper idle clock",
    has_all(
        uitask,
        (
            "#if UI_BLE_PIN_PAGE",
            "static int renderBlePinPage",
            "return !_settings_open && the_mesh.getBLEPin() != 0;",
            "ble_enabled && _task->hasConnection(), ble_enabled",
            "isBlePinPage()",
        ),
    )
    and "return renderBlePinPage(display, the_mesh.getBLEPin(), false);" not in uitask
    and "_page = HomePage::BLE_PIN;" not in home_constructor_block
    and has_all(
        mymesh,
        (
            "BLE_PIN_PERSIST_RANDOM",
            "_prefs.ble_pin = _active_ble_pin;",
            "if (!_store->savePrefs(_prefs))",
            "_prefs.ble_pin = 0;",
            "_active_ble_pin = BLE_PIN_CODE;",
        ),
    ),
    "the PIN must be opened by the user, never hijack idle UI, and remain stable until erase/reset",
)

reset_home_block = between(uitask, "void resetToFirstPage()", "void readGpsUiState")
connection_block = between(uitask, "void UITask::updateConnectionState()", "void UITask::handlePendingPopupWake()")
wake_block = between(uitask, "void UITask::markDisplayWake", "void UITask::resetButtonStateAfterWake")
popup_wake_block = between(uitask, "void UITask::handlePendingPopupWake()", "void UITask::shutdown")
check(
    "Messages, telemetry, auto-home and wake return to normal UI instead of BLE PIN",
    has_all(
        reset_home_block,
        ("_page = defaultHomePage();",),
    )
    and "getBLEPin" not in reset_home_block
    and "HomePage::BLE_PIN" not in reset_home_block
    and has_all(
        connection_block,
        (
            "home != NULL && curr == home && ((HomeScreen*)home)->isBlePinPage()",
            "_next_refresh = 0;",
        ),
    )
    and "resetToFirstPage()" not in connection_block
    and "connected && idle_saver != NULL && curr == idle_saver" not in connection_block
    and has_all(
        wake_block,
        ("gotoHomeFirstScreen();",),
    )
    and "getBLEPin" not in wake_block
    and "curr != msg_preview" not in wake_block
    and has_all(
        popup_wake_block,
        (
            "setCurrScreen(msg_preview);",
            "markDisplayWake(false);",
        ),
    ),
    "PIN onboarding must never take priority over the clock, saver, telemetry or message popup",
)

check(
    "Wireless Paper exact simulator covers the BLE PIN page",
    has_all(
        wireless_simulator,
        (
            "def render_ble_pin",
            'Canvas("ble_pin")',
            '"ПИНКОД BLE"',
            '"PIN / PASSKEY: ЭТИ 6 ЦИФР"',
        ),
    ),
    "the onboarding page must use the real embedded 5x7 Cyrillic glyph metrics",
)

check(
    "T096 and T114 exact simulators sweep the BLE PIN page",
    has_all(
        simulator,
        (
            "def render_ble_pin",
            'profiles["T096"]',
            "for profile in t114_active",
            '"no_pin_overlap"',
        ),
    ),
    "all T096 families and all ten T114 public fonts must keep the complete PIN page in bounds",
)

check(
    "V4.3 and ProMicro OLED styles sweep the BLE PIN page",
    has_all(
        oled_simulator,
        (
            '"BLE PIN"',
            "def ble_pin_scene",
            '"код в приложении"',
            "for row, style in enumerate(STYLES)",
        ),
    ),
    "all five 128x64 OLED spacing styles must keep the onboarding page in bounds",
)

keyboard_targets = ("T096", "T114", "ProMicro", "V4.3 OLED", "Wireless Paper FULL")

for name, block in effective.items():
    check(
        f"{name}: DM-only profile and public release marker",
        "UI_UNREAD_DIRECT_ONLY=1" in block and "SmartUI 0.25" in block,
        "every public profile must use DM-only unread and carry the SmartUI 0.25 marker",
    )
    check(
        f"{name}: experimental Phone GPS is disabled",
        "UI_PHONE_GPS=1" not in block,
        "SmartUI PS17 must not inherit UI_PHONE_GPS=1",
    )

for name in keyboard_targets:
    check(
        f"{name}: keyboard and targeted send enabled",
        "UI_QUICK_REPLY_KEYBOARD=1" in effective[name],
        "feature-parity builds must expose the keyboard and target picker",
    )

check(
    "Wireless Paper publishes one FULL keyboard profile without forest decoration",
    "UI_QUICK_REPLY_KEYBOARD=1" in effective["Wireless Paper FULL"]
    and "UI_EINK_FOREST_BACKDROP=0" in effective["Wireless Paper FULL"],
    "the single Paper release must keep targeted typing and plain clock background",
)

check(
    "Publication scope is five boards with one Wireless Paper FULL profile",
    tuple(target_sections) == (
        "T096", "T114", "ProMicro", "V4.3 OLED", "Wireless Paper FULL"
    ),
    "keep the three nRF52 targets, V4.3 OLED and one documented e-paper profile",
)

check(
    "ProMicro enables the same extended Smart UI settings",
    "UI_SMART_B11_EXTRAS=1" in effective["ProMicro"],
    "ProMicro must expose the same favourites/status UI as T096 and T114",
)

check(
    "ProMicro explicitly opts into optional external UART GPS",
    "SMARTUI_OPTIONAL_UART_GPS=1" in effective["ProMicro"]
    and "-UENV_INCLUDE_GPS" not in effective["ProMicro"]
    and "ENV_INCLUDE_GPS=1" in parse_ini_sections(config_sources["ProMicro"])["Promicro"],
    "the RA62 target must use the nonblocking optional receiver, off by default",
)

gpsless_clock_guard = between(
    uitask,
    "// A GPS-less board must not advertise a permanently disabled",
    "} else\n#endif",
)
device_status = between(uitask, "else if (_page == HomePage::DEVICE_STATUS)", "else if (_page == HomePage::HARDWARE_TEST)")
check(
    "GPS-less clock and device status hide nonexistent GPS chrome",
    has_all(
        gpsless_clock_guard + device_status,
        (
            "#if ENV_INCLUDE_GPS == 1 || UI_PHONE_GPS == 1",
            "drawUiMuteStatusIcon(display, name_x, 0, name_right - name_x);",
            "#elif defined(RADIO_FEM_RXGAIN)",
            'snprintf(tmp, sizeof(tmp), "Радио SX1262");',
        ),
    ),
    "a board without GPS must not show a permanent GPS OFF/НЕТ label",
)

for name in ("T096", "T114", "ProMicro"):
    check(
        f"{name}: one common melody list",
        "UI_SMART_B12_TONE_LIST=1" in effective[name],
        "the tone-capable target must use the common B12 melody selector",
    )

for name in target_sections:
    check(
        f"{name}: obsolete profile and export/import pages stay hidden",
        "UI_SMART_B12_TONE_LIST=1" in effective[name],
        "B12 is also the established gate that removes SMART_PROFILE and SETTINGS_TRANSFER",
    )

for name in target_sections:
    check(
        f"{name}: real ADC calibration page enabled",
        "UI_ADC_MULTIPLIER_PAGE=1" in effective[name],
        "all five supported boards implement a mutable battery ADC multiplier",
    )

for name in target_sections:
    check(
        f"{name}: backward BLE time correction enabled",
        "BLE_TIME_SYNC_ACCEPT_BACKWARD=1" in effective[name],
        "a bad future RTC value must not block correction from the companion app",
    )

check(
    "V4.3 profile is OLED, FEM-on with optional sound disabled by default",
    has_all(
        effective["V4.3 OLED"],
        (
            "UI_V4_3_OLED_PROFILE=1",
            "RADIO_FEM_RXGAIN=1",
            "UI_TONE_FALLBACK_TO_ALERT=0",
            "UI_SOUND_SETTINGS_GROUP=1",
            "UI_OPTIONAL_NOTIFY_TONE=1",
            "PIN_MSG_TONE=-1",
            "DEFAULT_NOTIFY_TONE_PIN=-1",
        ),
    ),
    "the 128x64 OLED V4.3 keeps LNA/FEM and no active tone GPIO until explicitly selected",
)

for name in ("Wireless Paper FULL",):
    check(
        f"{name}: shared e-paper/LoRa rail is protected",
        has_all(
            effective[name],
            ("AUTO_OFF_MILLIS=0", "MESHCORE_E213_PROFILE_FONTS=1", "E213_KEEP_SHARED_VEXT_ON=1",
             "UI_SOUND_SETTINGS_GROUP=1", "UI_OPTIONAL_NOTIFY_TONE=1", "PIN_MSG_TONE=-1",
             "DEFAULT_NOTIFY_TONE_PIN=-1", "UI_NOTIFY_GPIO_SELECT=0"),
        ),
        "GPIO45/VEXT powers both display and radio; auto-off would kill LoRa",
    )

for name, source in adc_boards.items():
    check(
        f"{name}: ADC multiplier is a real board capability",
        has_all(source, ("setAdcMultiplier", "getAdcMultiplier"))
        and ("adc_mult" in source or name in ("T096", "ProMicro")),
        "do not expose a calibration page whose Board setter always returns false",
    )

adc_cancel = between(uitask, "void cancelAdcEdit()", "#endif")
adc_adjust = between(uitask, "void adjustAdcMultiplier", "void cancelAdcEdit")
adc_render = between(uitask, "} else if (_page == HomePage::ADC)", "#endif")
adc_preview = between(uitask, "uint16_t UITask::getAdcPreviewMilliVolts", "bool UITask::setAdcMultiplier")
adc_safety = between(uitask, "smartui::BatteryReading UITask::readSafetyBattery", "bool UITask::hasTrustedTime")
adc_setter = between(uitask, "bool UITask::setAdcMultiplier", "void UITask::toggleBuzzer")
adc_factory_reset = between(uitask, "bool restoreAdcDefault", "bool isBlePinPage")
check(
    "ADC calibration is bounded, transactional, cancellable and explicitly resettable",
    has_all(
        adc_calibration,
        (
            "board_default * 0.75f",
            "board_default * 1.25f",
            "!isfinite(requested)",
            "requested == 0.0f",
            "saturatingBatteryMilliVolts",
        ),
    )
    and all("normalizeAdcMultiplier" in source and "saturatingBatteryMilliVolts" in source
            for source in adc_boards.values())
    and has_all(adc_adjust, ("_adc_draft = clampAdcMultiplier",))
    and "setAdcMultiplier" not in adc_adjust
    and has_all(adc_cancel, ("_adc_edit = false;", "_adc_draft = 0.0f;"))
    and "setAdcMultiplier" not in adc_cancel
    and "_task->getAdcPreviewMilliVolts(_adc_draft)" in adc_render
    and has_all(adc_preview, (
        "smartui::adcPreviewMilliVolts(_board->getBattMilliVolts()",
        "_board->getAdcMultiplier()",
        "draft_multiplier",
    ))
    and adc_safety.count("_board->getBattMilliVolts()") == 3
    and "getAdcPreviewMilliVolts" not in adc_safety
    and has_all(
        adc_setter,
        (
            "!isfinite(multiplier)",
            "if (!_board->setAdcMultiplier(multiplier))",
            "if (save)",
            "_node_prefs->adc_multiplier = multiplier;",
            "_low_batt_strikes = 0;",
        ),
    )
    and has_all(
        adc_ui_policy + adc_factory_reset + native_policy_tests,
        (
            "adcFactoryResetConfirmed",
            "settings_open && reset_page && !editing && confirmed",
            "_task->setAdcMultiplier(0.0f, true)",
            "FactoryResetRequiresSeparatePageAndExplicitConfirmation",
            "AcceptsResetAndSaneBoardSpecificWindow",
            "ConversionIsRoundedAndSaturating",
        ),
    ),
    "preview/cancel must not persist; only an explicitly confirmed separate reset page stores the board-default sentinel",
)

check(
    "Legacy buzzer GPIO repair is compiled and applied",
    has_all(
        mymesh + nodeprefs,
        (
            "#ifndef DEFAULT_NOTIFY_REPAIR_LEGACY",
            "#if DEFAULT_NOTIFY_REPAIR_LEGACY",
            'def("pin_fix", _parent->notify_pin_fix_version);',
            "inline bool migrateLegacyNotifyPins",
            "prefs.notify_tone_pin == alert_pin",
            "prefs.notify_pin_fix_version = target_version;",
            "bool startup_prefs_repaired = adc_prefs_repaired;",
            "startup_prefs_repaired = startup_prefs_repaired || notify_prefs_changed;",
            "if (startup_prefs_repaired && !_store->savePrefs(_prefs))",
        ),
    ),
    "repair the saved legacy tone pin once and commit it together with any independent ADC repair",
)

check(
    "Notification pages and favorite fallbacks follow board capabilities",
    has_all(effective["Wireless Paper FULL"], ("UI_NOTIFICATION_SETTINGS=1", "UI_OPTIONAL_NOTIFY_TONE=1"))
    and has_all(
        uitask,
        (
            "#ifndef UI_NOTIFICATION_SETTINGS",
            "uint8_t resolvedFavoritePageAt(uint8_t slot) const",
            "return defaultFavoritePageAt(slot);",
            "if (page == HomePage::ALERTS || page == HomePage::IMPORTANT_NOTIFY) return false;",
            'snprintf(out, out_len, "ЭКРАН");',
        ),
    ),
    "Paper exposes optional tone settings while builds without outputs keep their dead-page and favorite guards",
)

check(
    "Compact-settings landing page reports the real group count",
    has_all(
        uitask,
        (
            'snprintf(tmp, sizeof(tmp), "%u компактных разделов",',
            "(unsigned)COMPACT_SETTINGS_GROUP_COUNT",
        ),
    )
    and '"7 компактных разделов"' not in uitask,
    "profiles without the sound group must not claim seven sections",
)

prefs_root_scan = between(datastore, "static bool prefsHasRootKey", "static bool readLegacySmartUiTail")
prefs_loader = between(datastore, "void DataStore::loadPrefs", "bool DataStore::loadPrefsInt")
check(
    "SmartUI migration recognises only an exact root key and commits the legacy tail once",
    has_all(
        prefs_root_scan,
        (
            "bool in_string = false;",
            "if (depth != 1)",
            "strcmp(key, wanted) == 0",
        ),
    )
    and has_all(
        prefs_loader,
        (
            'const char* candidates[] = {target, scratch, backup};',
            "NodePrefs candidate(prefs);",
            'has_smart_ui = prefsHasRootKey(file, "smart_ui");',
            "prefs_ok = candidate.loadSerial(file);",
            "prefs = candidate;",
            "if (!has_smart_ui && _fs->exists(\"/new_prefs\"))",
            "NodePrefs migrated(prefs);",
            "readLegacySmartUiTail(legacy, migrated)",
            "prefs = migrated;",
            "savePrefs(prefs);",
        ),
    )
    and "LEGACY_SMART_UI_PREFS_OFFSET = 140" in datastore,
    "nested/string occurrences must not suppress migration; malformed candidates must not partially mutate live prefs, and saving smart_ui is the durable one-time marker",
)

check(
    "ConfigSerializer accepts exactly one complete root object for recovery",
    has_all(
        config_serializer,
        (
            "bool root_started = false;",
            "bool root_closed = false;",
            "if (sp != 0 || root_closed)",
            "root_closed = true;",
            "if (root_closed && context.success)",
            "if (!is_whitespace((char)value))",
            "!root_started || !root_closed || sp != 0 || next_tok == TOK_ERROR",
            "return context.success;",
        ),
    )
    and has_all(
        native_policy_tests,
        (
            "LoadSerial_RejectsEmptyOrWhitespaceOnlyInput",
            "LoadSerial_RejectsTrailingPartialData",
            "LoadSerial_UnmatchedBraces",
            "SaveSerial_ReportsMidStreamWriteFailure",
        ),
    ),
    "empty, truncated, multiple/trailing or failed-write generations must be rejected so .tmp/.bak recovery is not suppressed",
)

prefs_saver = between(datastore, "bool DataStore::savePrefs", "void DataStore::loadContacts")
contacts_storage = between(datastore, "void DataStore::loadContacts", "void DataStore::loadChannels")
channels_storage = between(datastore, "void DataStore::loadChannels", "#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)")
check(
    "Preferences, contacts and channels use scratch verification and backup recovery",
    has_all(
        prefs_saver,
        (
            'scratch = "/prefs.json.tmp"',
            'backup = "/prefs.json.bak"',
            "_prefs.saveSerial(file)",
            "std::unique_ptr<NodePrefs> verification(new (std::nothrow) NodePrefs(_prefs));",
            "if (!verification) {",
            "_prefs_save_error = PrefsSaveError::NO_MEMORY;",
            "attempt < 2",
            "prefsPrimaryAllowsBackupReclaim(_fs, target, *verification)",
            "verification->loadSerial(verify_file)",
            "memcmp(verification->quick_replies, _prefs.quick_replies,",
            "commitScratch(_fs, target, scratch, backup,",
            "prefsFileValid(_fs, target, *verification)",
        ),
    )
    and prefs_saver.index("if (!verification)") < prefs_saver.index("prepareScratch(")
    and has_all(
        contacts_storage,
        (
            '"/contacts3.tmp"',
            '"/contacts3.bak"',
            "chooseContactCandidate",
            "commitScratch(",
            'target = "/contacts3"',
            "commitScratch(fs, target, scratch, backup,",
            "contactRecordFileValid(fs, target)",
            "digest.crc32 == expected_crc.value()",
            "digestFile",
        ),
    )
    and has_all(
        datastore,
        (
            'legacyScratch() { return "/channels2.tmp"; }',
            'backup() { return "/channels2.bak"; }',
            'stage() { return "/channels2.next"; }',
        ),
    )
    and has_all(
        channels_storage,
        (
            "chooseChannelCandidate(fs, snapshot)",
            "host->onChannelLoaded(i, snapshot.slots[i])",
            "_channels_ready = snapshot.writable",
            "if (!_channels_ready) return false;",
            "commitScratch(fs, ChannelFiles::primary(), ChannelFiles::stage(),",
            "channelRecordFileValid(fs, ChannelFiles::primary(), &target_readable)",
            "digestFile(fs, ChannelFiles::stage(), digest)",
            "digest.crc32 == expected_crc.value()",
        ),
    )
    and (
        channel_candidates := between(datastore, "static mesh::storage::RecoveryCandidate chooseChannelCandidate(",
                                      "static const char* candidatePath(")
    ).find("ChannelFiles::stage()") == -1
    and 0 <= channel_candidates.find("ChannelFiles::primary()") < channel_candidates.find("ChannelFiles::backup()") < channel_candidates.find("ChannelFiles::legacyScratch()")
    and has_all(
        storage_transaction + native_policy_tests,
        (
            "chooseRecoveryCandidate",
            "RecoveryCandidate::TEMPORARY",
            "RecoveryCandidate::BACKUP",
            "RecoversValidatedTemporaryAfterRotationInterruption",
            "FallsBackToBackupWhenNewGenerationIsIncomplete",
            "Crc32MatchesStandardVectorAndStreamingUpdates",
        ),
    ),
    "writers must verify scratch contents before publication and retain recovery candidates; source checks do not prove every power-loss scenario",
)

migration_storage = between(datastore, "static bool copyFileTransactional", "}  // namespace") + between(
    datastore, "void DataStore::migrateToSecondaryFS", "bool DataStore::putBlobByKey"
)
check(
    "Secondary-filesystem migration verifies size and CRC before deleting either source",
    has_all(
        migration_storage,
        (
            "copyFileTransactional",
            "filesMatch(source_fs, source, dest_fs, scratch)",
            "filesMatch(source_fs, source, dest_fs, dest)",
            "safe_to_remove_source",
            "if (safe_to_remove_source)",
            "_fs->remove(path)",
            "_fsExtra->remove(path)",
        ),
    )
    and has_all(storage_transaction, ("class Crc32", "0xEDB88320u")),
    "cross-filesystem copy must be byte-for-byte verified and preserve both copies on ambiguity or interruption",
)

check(
    "Identity corruption and filesystem mount failure stop before radio/BLE startup",
    has_all(
        identity_store,
        (
            "IdentityLoadStatus",
            "identityIsCoherent",
            "chooseIdentityCandidate",
            "CORRUPT_OR_IO",
            "NOT_FOUND",
            "commitIdentityScratch",
            'makeSiblingPath(filename, ".tmp"',
            'makeSiblingPath(filename, ".bak"',
        ),
    )
    and has_all(
        mymesh,
        (
            "loadMainIdentityStatus",
            "IdentityLoadStatus::CORRUPT_OR_IO",
            "IdentityLoadStatus::NOT_FOUND",
            "saveMainIdentity(self_id)",
        ),
    )
    and has_all(
        main_source,
        (
            "storage_ready = InternalFS.begin();",
            "storage_ready = LittleFS.begin();",
            "storage_ready = SPIFFS.begin(false);",
            "if (!storage_ready)",
            'showFatalStorageError(disp, "STORAGE ERROR"',
            "if (!mesh_started)",
            'showFatalStorageError(disp, "IDENTITY ERROR"',
            "halt();",
            "bluetooth_interface.begin",
        ),
    )
    and main_source.index("if (!mesh_started)") < main_source.index("bluetooth_interface.begin"),
    "mount failure must never auto-format, and a corrupt existing identity must never be silently replaced or advertised",
)

check(
    "BLE time sync validates range and can repair a future RTC",
    has_all(
        mymesh + meshcore_h,
        (
            "BLE_TIME_SYNC_MIN_UNIX 1704067200UL",
            "BLE_TIME_SYNC_MAX_UNIX 2208988800UL",
            "bool backward = secs < curr;",
            "bool sane_time = secs >= BLE_TIME_SYNC_MIN_UNIX",
            "!backward || BLE_TIME_SYNC_ACCEPT_BACKWARD",
            "rtc->setCurrentTimeAndRebaseUnique(secs);",
            "last_unique = applied > 0 ? applied - 1 : 0;",
        ),
    ),
    "phone time must be sane, while enabled targets may move the RTC backward",
)

check(
    "RTC source quality is explicit: estimates remain untrusted and never become retained truth",
    has_all(
        rtc_sources,
        (
            "virtual bool isTimeTrusted()",
            "virtual void setEstimatedTime(uint32_t time)",
            "meshRtcTimestampPlausible",
            "CLOCK_MAGIC_NUM        0xAA55CC34",
            "RTC_BACKUP_MAGIC  0xAA55CC34",
            "time_trusted = false;",
            "_time_trusted = false;",
            "_hardware_time_trusted = false;",
            "rtc->setEstimatedTime(estimate);",
        ),
    )
    and "base_time = 1772323200" not in rtc_sources
    and "tv.tv_sec = 1772323200" not in rtc_sources
    and has_all(
        uitask + native_policy_tests,
        (
            "rtc_clock.isTimeTrusted()",
            "meshRtcTimestampPlausible(rtc_clock.getCurrentTime())",
            "if (!hasTrustedTime() || rtc_now < UI_RTC_VALID_MIN) return;",
            "PlausibilityDoesNotAcceptBootSeedsOrAbsurdDates",
            "SelectsOnlyTheNewestPlausibleContactTimestamp",
            "ProducesAOneSecondEstimateWithoutOverflow",
        ),
    ),
    "contact timestamps may improve packet ordering, but only BLE/GPS or plausible hardware/retained RTC may enable clocks and scheduled night mode",
)

timezone_picker_input = between(
    uitask,
    "if (_page == HomePage::TIMEZONE_PICKER)",
    "#endif\n#if UI_APPEARANCE_MENU",
)
check(
    "Timezone is persisted in minutes and saved only by explicit picker confirmation",
    has_all(
        nodeprefs + mymesh,
        (
            "int16_t timezone_offset_minutes = 360;",
            'def("tz_min", _parent->timezone_offset_minutes);',
            "timezone_offset_minutes = other.timezone_offset_minutes;",
            "normalizeTimezoneOffsetMinutes",
            "value < -720 || value > 840 || value % 30 != 0",
        ),
    )
    and has_all(
        uitask,
        (
            "static const int16_t TIMEZONE_MINUTES_MIN = -720;",
            "static const int16_t TIMEZONE_MINUTES_MAX = 840;",
            "static const int16_t TIMEZONE_MINUTES_STEP = 30;",
            "(TIMEZONE_MINUTES_MAX - TIMEZONE_MINUTES_MIN) / TIMEZONE_MINUTES_STEP + 1;",
            "return (int16_t)(TIMEZONE_MINUTES_MIN + index * TIMEZONE_MINUTES_STEP);",
            'snprintf(out, out_len, "UTC%c%02d:%02d"',
            "bool changed = selected != _task->getTimezoneOffsetMinutes();",
            "if (changed) _task->setTimezoneOffsetMinutes(selected, true);",
            "return uiApplyTimezoneOffset(utc_time, getTimezoneOffsetSeconds());",
        ),
    )
    and has_all(
        timezone_picker_input,
        (
            "if (c == KEY_LEFT || c == KEY_PREV)",
            "if (c == KEY_NEXT || c == KEY_RIGHT)",
            "if (c != KEY_ENTER) return false;",
            "if (_timezone_picker_cursor < TIMEZONE_CHOICE_COUNT)",
            "_page = HomePage::SETTINGS;",
        ),
    )
    and "the_mesh.savePrefs" not in between(
        timezone_picker_input, "if (c == KEY_LEFT", "if (c != KEY_ENTER)"
    ),
    "the civil range is UTC-12:00..UTC+14:00 in 30-minute steps; scrolling or Cancel must not write flash",
)

clock_uptime_renderer = between(
    uitask, "static bool drawClockUptimeBetween", "#if UI_BLE_PIN_PAGE"
)
paper_idle_clock = between(
    uitask, "static int renderPaperIdleClock", "class PaperIdleClockScreen"
)
check(
    "Uptime uses total hours and minutes below the clock on every display layout",
    has_all(
        clock_uptime,
        (
            "formatClockUptime",
            '"U %sh%02um"',
            "uptime_seconds / 3600ULL",
            "hours[--pos] = char('0' + value % 10ULL);",
            "value /= 10ULL;",
            "while (value != 0);",
            "(uptime_seconds / 60ULL) % 60ULL",
            "clockUptimeRightEdge",
            "if (left < (int32_t)left_used + gap) return -1;",
        ),
    )
    and has_all(
        clock_uptime_renderer,
        (
            "display.getTextWidth(text)",
            "clockUptimeRightEdge",
            "if (right < 0) return false;",
            "display.drawTextRightAlign(right, y, text);",
        ),
    )
    and "86400" not in clock_uptime
    and has_all(
        uitask,
        (
            "drawClockUptimeBetween(display, _task, 0, display.width(), 35);",
            "drawClockUptimeBetween(display, _task, 0, display.width(), 57);",
            "int date_y = compact_clock ? 34 : 38;",
            "drawClockUptimeBetween(display, _task, 0, date_left - 4, date_y);",
            "int uptime_y = date_y;",
            "drawClockUptimeBetween(display, _task, 0, display.width(), uptime_y);",
        ),
    )
    and has_all(
        paper_idle_clock,
        (
            "int node_width = battery_left - 8;",
            "display.drawTextCentered(display.width() / 2, 34, tmp);",
            "drawClockUptimeBetween(display, task, 45, 206, 67);",
            "display.drawTextCentered(display.width() / 2, 83, tmp);",
        ),
    )
    and has_all(
        uitask_h + uitask + native_policy_tests,
        (
            "uint64_t _uptime_accumulated_ms;",
            "_uptime_accumulated_ms += (uint32_t)(now - _uptime_last_millis);",
            "updateUptime((uint32_t)millis());",
            "AlwaysShowsTotalHoursAndMinutes",
            '"U 40h05m"',
            '"U 1193h02m"',
            "PlacementUsesMeasuredWidthAndNeverOverlapsNeighbours",
        ),
    )
    and "HomePage::UPTIME" not in uitask
    and '"Аптайм"' not in uitask,
    "all five displays must reserve a below-clock measured text lane; 40 hours stays 40 hours, including millis rollover, with no uptime menu page",
)

check(
    "Wireless Paper driver uses exact Cyrillic profiles and clipped e-paper drawing",
    has_all(
        e213,
        (
            '"Стандарт"',
            '"Четкий"',
            '"Компакт"',
            '"Моно"',
            '"Плотный"',
            "meshcoreReadUtf8Codepoint",
            "fillRectClipped",
            "display_crc.update<ColorVal>(bkg)",
            "E213_FULL_REFRESH_EVERY",
        ),
    ),
    "the 250x122 target must not fall back to the stock Latin renderer or draw outside the panel",
)

check(
    "No SmartUI PS17 target config retains Phone GPS",
    all("UI_PHONE_GPS=1" not in text for text in config_sources.values()),
    "remove the old positive Phone GPS build flag instead of hiding the menu only",
)

phone_command = between(mymesh, "} else if (cmd_frame[0] == CMD_SET_PHONE_GPS)",
                        "} else if (cmd_frame[0] == CMD_GET_DEVICE_TIME)")
phone_source = between(mymesh, "bool MyMesh::setGpsSource", "bool MyMesh::setPhoneGpsFix")
phone_fix = between(mymesh, "bool MyMesh::setPhoneGpsFix", "bool MyMesh::getShareableLocation")
phone_enabled = between(mymesh_h, "bool isPhoneGpsEnabled() const", "bool isPhoneGpsFresh() const")
custom_vars = between(mymesh, "} else if (cmd_frame[0] == CMD_GET_CUSTOM_VARS)",
                      "} else if (cmd_frame[0] == CMD_SET_CUSTOM_VAR")
phone_vars = between(custom_vars, "#if UI_PHONE_GPS == 1", "#endif")
check(
    "Disabled Phone GPS is hardened at runtime and BLE boundary",
    has_all(phone_command, ("#if UI_PHONE_GPS == 1", "#else\n    writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);"))
    and has_all(phone_source, (
        "#else\n  source = GPS_SOURCE_HW;",
        "if (_prefs.gps_source == source) return true;",
        "if (save && !commitPrefsOrRollback(before))",
        "return false;",
    ))
    and "#if UI_PHONE_GPS != 1" in phone_fix and "return false;\n#else" in phone_fix
    and "#else\n    return false;" in phone_enabled
    and "_prefs.gps_source = GPS_SOURCE_HW;" in mymesh
    and has_all(phone_vars, ('vars.append("gps_source",', 'vars.append("phone_gps",'))
    and custom_vars.count('vars.append("gps_source",') == 1
    and custom_vars.count('vars.append("phone_gps",') == 1
    and has_all(custom_vars, (
        "smartui::CustomVarsWriter vars((char *)&out_frame[1], sizeof(out_frame) - 1);",
        "if (!vars.append(sensors.getSettingName(i), sensors.getSettingValue(i))) break;",
        "_serial->writeFrame(out_frame, 1 + vars.size());",
    ))
    and "strcpy(" not in custom_vars,
    "old PHONE prefs and command 44 stay disabled; both Phone GPS fields remain gated inside the bounded writer",
)

companion_handler = between(mymesh, "void MyMesh::handleCmdFrame", "void MyMesh::checkCLIRescueCmd")
serial_reader = between(mymesh, "void MyMesh::checkSerialInterface", "void MyMesh::loop")
check(
    "Companion frames are shape-checked before any command field is read",
    has_all(
        frame_validation,
        (
            "class FrameReader",
            "minimumCommandFrameLength",
            "validateCommandFrame",
            "kFrameTooShort",
            "kFrameInvalidPath",
            "kFrameInvalidShape",
            "encodedPathByteLength",
            "length > capacity",
        ),
    )
    and has_all(
        companion_handler,
        (
            "companion::validateCommandFrame(",
            "if (frame_status != companion::kFrameValid)",
            "writeErrFrame(ERR_CODE_ILLEGAL_ARG);",
            "return;",
        ),
    )
    and companion_handler.index("validateCommandFrame") < companion_handler.index("cmd_frame[0]")
    and has_all(serial_reader, ("memset(cmd_frame, 0, sizeof(cmd_frame));",
                                "_serial->checkRecvFrame(cmd_frame)"))
    and has_all(
        native_policy_tests,
        (
            "NeverAdvancesPastTheProvidedFrame",
            "EveryCommandAndInRangeLengthHasABoundedResult",
            "DestructiveAndScopeCommandsRequireCompleteShapes",
            "OversizeFramesAreRejectedBeforeParsing",
        ),
    ),
    "short/truncated/path-invalid commands must fail at the transport boundary and a new frame must never inherit stale bytes from the previous command",
)

check(
    "Companion CLI claims protocol 14 with contact-gated remote execution and rejects archived C9",
    '#define FIRMWARE_VER_CODE 14' in mymesh_h
    and 'vars.append("smartui_cli", "1")' in mymesh
    and 'vars.append("smartui_api"' not in mymesh
    and 'if (cmd_frame[0] == 201)' in companion_handler
    and 'writeErrFrame(ERR_CODE_UNSUPPORTED_CMD);' in companion_handler
    and 'handleLocalCliFrame(len);' in companion_handler
    and 'handleSmartUiApiFrame(' not in mymesh
    and 'onCLICommandFrameRecv(' in mymesh
    and 'vars.append("remote_cli", "1")' in mymesh
    and 'isRemoteCLIAllowed()' in mymesh,
    "CMD66 stays local; radio text type 3 uses explicit per-contact Remote CLI permission; archived C9 stays disabled",
)

check(
    "Local CLI framing is bounded, prefix-correlated and mode-response gated",
    has_all(cli_header, ('COMMAND = 66', 'RESPONSE = 29', 'MAX_FRAME = 160',
                         'MAX_COMMAND = 156', 'MAX_REPLY = 156'))
    and has_all(cli_router, ('Error: invalid command', 'Error: invalid prefix',
                            'validReplyText', 'resetSession();',
                            'OK ui mode target=%s state=pending'))
    and 'if (arm_mode && queued == reply_length)' in mymesh
    and 'resetSmartUiCliSession();' in mymesh,
    "malformed requests cannot execute, replies fit the transport, and only the exact queued mode response arms a switch",
)

check(
    "Channel-busy accounting is sampled, wrap-safe and rebased after sleep gaps",
    has_all(
        channel_busy_policy + mymesh,
        (
            "channelBusySampleDue",
            "static_cast<uint32_t>(now - previous)",
            "elapsed > interval_ms * 2U",
            "static const uint32_t SAMPLE_INTERVAL_MS = 100;",
            "channelBusyElapsedToAccount",
            "_radio->isReceiving()",
        ),
    )
    and has_all(
        native_policy_tests,
        (
            "PollsOnlyAtTheConfiguredWrapSafeInterval",
            "AccountsShortSamplesButNotSleepSizedGaps",
        ),
    ),
    "SPI radio-state polling must not run in the hot loop, and an instantaneous RX state after sleep must not be charged to the whole sleep interval",
)

mention_handler = between(mymesh, "bool MyMesh::textMentionsNodeName", "#ifndef UI_FONT_PREF_MAX")
check(
    "Mention disambiguation computes one network snapshot outside the loop-task stack",
    has_all(
        mymesh_h + mention_handler,
        (
            "NetworkStatusEntry mention_status_scratch[NETWORK_STATUS_TABLE_SIZE];",
            "int recent_count = -1;",
            "if (recent_count < 0)",
            "getRecentNetworkStatus(mention_status_scratch",
            "const NetworkStatusEntry& entry = mention_status_scratch[i];",
        ),
    )
    and "NetworkStatusEntry recent[NETWORK_STATUS_TABLE_SIZE]" not in mention_handler,
    "a channel mention must not allocate about 1 KB per callback or recompute the same network table for every ambiguous token",
)

notify_handler = between(uitask, "bool handleCompactSettingsInput(char c)", "bool isSettingsItem")
notify_picker_input = between(notify_handler, "if (_page == HomePage::NOTIFY_PICKER)",
                              "#if UI_APPEARANCE_MENU")
notify_navigation = between(notify_picker_input, "if (c == KEY_LEFT", "if (c != KEY_ENTER) return false;")
check(
    "Notification picker navigation and cancellation cannot save or apply hardware",
    has_all(notify_navigation, ("_notify_picker.move(-1);", "_notify_picker.move(1);"))
    and not any(token in notify_navigation for token in
                ("savePrefs", "applyNotifyPickerChoice", "configureMsg", "_node_prefs->"))
    and has_all(notify_picker_input, (
        "if (c != KEY_ENTER) return false;",
        "if (_notify_picker.selected(value)) {",
        "applyNotifyPickerChoice(value);",
        "_notify_picker.reset();",
        "_page = HomePage::SETTINGS;",
    ))
    and notify_picker_input.count("applyNotifyPickerChoice(value);") == 1
    and "savePrefs" not in notify_picker_input,
    "browsing changes only the draft; Enter applies a real option once and Cancel only returns to settings",
)

notify_setter_specs = (
    ("setNotifyLedPin(int pin)", "setNotifyTonePin", "getMsgAlertPin() == pin"),
    ("setNotifyTonePin(int pin)", "setNotifyVibePin", "getMsgTonePin() == pin"),
    ("setNotifyVibePin(int pin)", "cycleNotifySound", "getMsgVibePin() == pin"),
    ("setNotifyToneVolume(uint8_t volume)", "toggleNotifyTone8Bit", "getNotifyToneVolume() == volume"),
    ("setNotifyToneResonanceHz(uint16_t frequency)", "toggleNotifyToneBridge", "getNotifyToneResonanceHz() == frequency"),
)
notify_setter_blocks = [
    (between(uitask, f"void UITask::{start}", f"void UITask::{end}"), unchanged)
    for start, end, unchanged in notify_setter_specs
]
check(
    "Confirmed notification setters skip unchanged values and save only once",
    all(block.count("commitUiPrefs(before)") == 1
        and unchanged in block
        and block.index(unchanged) < block.index("const NodePrefs before")
        and "return;" in block[:block.index("const NodePrefs before")]
        and "the_mesh.savePrefs();" not in block
        for block, unchanged in notify_setter_blocks)
    and has_all(between(
        uitask, "void UITask::setCommonNotifyTone", "uint8_t UITask::getNotifyToneVolume"), (
            "bool changed =",
            "if (changed && !commitUiPrefs(before)) return;",
        ))
    and "the_mesh.savePrefs();" not in between(
        uitask, "void UITask::setCommonNotifyTone", "uint8_t UITask::getNotifyToneVolume"),
    "confirmation must not rewrite unchanged settings or duplicate the one durable preference write",
)

battery_getter = between(uitask, "uint16_t UITask::getLowBatteryShutdownThreshold() const",
                         "void UITask::toggleLowBatteryShutdown")
battery_toggle = between(uitask, "void UITask::toggleLowBatteryShutdown()", "uint8_t UITask::getUiFontCount")
check(
    "Battery shutdown uses an independent raw safety path with explicit validity",
    has_all(battery_getter, (
        "#if defined(AUTO_SHUTDOWN_MILLIVOLTS)",
        "smartui::batteryShutdownThreshold(isLowBatteryShutdownEnabled(),",
        "AUTO_SHUTDOWN_MILLIVOLTS, LOW_BATTERY_SHUTDOWN_FLOOR_MILLIVOLTS)",
        "#else\n  return 0;",
    ))
    and "_low_batt_strikes = 0;" in battery_toggle
    and has_all(uitask, (
        "const bool calibration_hold = _adc_calibration_service_active &&",
        "!_storage_recovery_active && _board != NULL && _board->isUsbPowerConfirmed();",
        "const uint16_t shutdownThreshold = calibration_hold ? 0 : smartui::effectiveBatteryShutdownThreshold(",
        "getLowBatteryShutdownThreshold(), LOW_BATTERY_SHUTDOWN_FLOOR_MILLIVOLTS,",
        "_board != NULL && _board->isExternalPowered());",
        "if (_low_batt_threshold != shutdownThreshold)",
        "const smartui::BatteryReading reading = readSafetyBattery();",
        "_low_batt_strikes = smartui::nextLowBatteryStrikeCount(_low_batt_strikes,",
        "reading, shutdownThreshold, LOW_BATTERY_SHUTDOWN_CONFIRM_COUNT);",
        "smartui::deadlineDueOrImmediate",
        "LOW_BATTERY_SHUTDOWN_CONFIRM_COUNT",
    ))
    and has_all(
        battery_policy,
        (
            "struct BatteryReading",
            "millivolts != 0",
            "if (!reading.valid) return strikes",
            "if (reading.millivolts >= threshold) return 0;",
            "medianBatteryReading",
            "return external_power_confirmed ? floor : normal;",
        ),
    )
    and has_all(
        between(uitask, "smartui::BatteryReading UITask::readSafetyBattery", "bool UITask::hasTrustedTime"),
        (
            "_board->getBattMilliVolts()",
            "medianBatteryReading(a, b, c)",
        ),
    )
    and between(uitask, "smartui::BatteryReading UITask::readSafetyBattery", "bool UITask::hasTrustedTime").count("_board->getBattMilliVolts();") == 3
    and "_battery_display" not in between(uitask, "smartui::BatteryReading UITask::readSafetyBattery", "bool UITask::hasTrustedTime")
    and has_all(
        native_policy_tests,
        (
            "SevereUndervoltageNeverFailsOpen",
            "AbsentReadingDoesNotCountOrEraseEvidence",
            "SafetyMedianIgnoresAbsentSamples",
            "DeadlineComparisonSurvivesMillisWrap",
        ),
    ),
    "0 alone means unavailable; every nonzero undervoltage must count, the display cache must not feed shutdown, and the 3.2/2.7 V policy must survive millis rollover",
)

check(
    "Display voltage uses a fresh median within one second and invalidates on wake/calibration",
    has_all(
        battery_display_cache,
        (
            "if (!_sampled || static_cast<uint32_t>(now - _sampled_at) >= interval_ms)",
            "const uint16_t a = read_mv();",
            "const uint16_t b = read_mv();",
            "const uint16_t c = read_mv();",
            "_millivolts = medianBatteryReading(a, b, c).millivolts;",
            "_sampled = false;",
        ),
    )
    and "#define UI_BATTERY_SAMPLE_MILLIS 1000UL" in uitask_h
    and all(int(interval) <= 1000 for block in effective.values()
            for interval in re.findall(r"UI_BATTERY_SAMPLE_MILLIS=(\d+)", block))
    and has_all(
        between(uitask, "uint16_t UITask::getBattMilliVolts() const", "smartui::BatteryReading UITask::readSafetyBattery"),
        ("_battery_display.read(now, UI_BATTERY_SAMPLE_MILLIS,",
         "_board ? _board->getBattMilliVolts() : 0"),
    )
    and "invalidateBatteryCache();" in wake_block
    and between(uitask, "bool UITask::setAdcMultiplier", "void UITask::toggleBuzzer").count("invalidateBatteryCache();") >= 3
    and has_all(
        battery_display_tests,
        (
            "RisingAndFallingStepsHaveNoHistoricSmoothing",
            "SlowPaperRefreshUsesPresentVoltageImmediately",
            "WakeAndCalibrationInvalidationBypassCacheInterval",
            "OneHighOrLowAdcSpikeDoesNotMoveTheDisplay",
            "MillisWrapKeepsTheOneSecondCacheInterval",
        ),
    ),
    "the display must not average historical frames into a fresh voltage; sleeping screens and e-paper must use current voltage on the next actual frame",
)

check(
    "Every beta profile defaults to 3.2 V protection with a non-disableable 2.7 V floor",
    all(
        has_all(block, ("AUTO_SHUTDOWN_MILLIVOLTS=3200",
                        "LOW_BATTERY_SHUTDOWN_FLOOR_MILLIVOLTS=2700"))
        and "DISABLE_LOW_BATTERY_SHUTDOWN=1" not in block
        for block in effective.values()
    )
    and has_all(
        mymesh + nodeprefs + battery_policy,
        (
            "LOW_BATTERY_SHUTDOWN_DEFAULT_ENABLED",
            "_prefs.low_battery_shutdown_enabled = LOW_BATTERY_SHUTDOWN_DEFAULT_ENABLED ? 1 : 0;",
            "return enabled ? normal : floor;",
        ),
    ),
    "the UI toggle may select the emergency floor, but it must never remove undervoltage protection entirely",
)

check(
    "Keyboard keeps the UTF-8 tail and a visible caret",
    has_all(
        uitask,
        (
            "drawRichTextTailEllipsized",
            "while (*visible && richTextWidth(display, visible) > suffix_width)",
            "if ((lead & 0xE0) == 0xC0) advance = 2;",
            "display.fillRect(cursor_x + 1, y + 1, 1, caret_h);",
            "drawRichTextTailEllipsized(display, 3, preview_text_y, w - 6, _quick_keyboard_text, true);",
        ),
    ),
    "tail clipping must advance by a complete UTF-8 codepoint and render the caret",
)

static_ellipsis = between(
    uitask,
    "static void drawRichTextStaticEllipsized",
    "static int drawRichTextTailEllipsized",
)
check(
    "Dense lists use a stable UTF-8 static ellipsis",
    has_all(
        static_ellipsis,
        (
            "nextWrappedRichLine",
            'const char* ellipsis = "...";',
            "memcpy(&line[len], ellipsis, 4);",
        ),
    )
    and uitask.count("drawRichTextStaticEllipsized") >= 10,
    "pickers must not marquee several rows independently while the user scans a list",
)

check(
    "Keyboard action keys use compact pictograms and readable page labels",
    has_all(
        uitask,
        (
            'QR_KB_PAGE_KEY("ТЯ", 1)',
            'QR_KB_PAGE_KEY("АС", 0)',
            "drawQuickKeyboardKey",
            "key.action == QR_KB_SPACE",
            "key.action == QR_KB_DELETE",
            "key.action == QR_KB_BACK",
        ),
    )
    and not any(f'showAlert("{word}"' in uitask_live for word in ("Full", "Empty", "Back", "Err")),
    "RU1/RU2/DEL/BK and live English editor errors must not return",
)

compact_helper = between(
    uitask,
    "static uint8_t uiPushCompactSettingsFont",
    "static void uiPopFont",
)
check(
    "T114 dense screens force the stable profile-0 bitmap font",
    has_all(
        compact_helper,
        (
            "#elif UI_NATIVE_TFT_PROFILE",
            "display.setUiFont(0);",
            "display.setTextSize(1);",
        ),
    )
    and uitask.count("#if UI_T096_PREMIUM_TFT || UI_NATIVE_TFT_PROFILE") >= 4,
    "keyboard and target picker must not inherit an XXL T114 body font",
)

target_renderer = between(uitask, "void renderQuickTargetPicker", "void renderQuickKeyboard")
check(
    "Target picker derives rows from real line height",
    has_all(
        target_renderer,
        (
            "const int line_h = display.getTextLineHeight();",
            "const int row_h = line_h;",
            "const int row_h = (h - list_y) / 4;",
            "int visible = (h - list_y) / row_h;",
        ),
    ),
    "T096 and T114 need separate, metric-aware dense-list geometry",
)
check(
    "Target picker reserves and draws a proportional 2px scrollbar",
    has_all(
        target_renderer,
        (
            "int text_right_guard = total > (uint16_t)visible ? 7 : 3;",
            "int thumb_h = (track_h * visible) / total;",
            "if (thumb_h < 4) thumb_h = 4;",
            "display.drawRect(track_x, track_y, 2, track_h);",
            "display.fillRect(track_x, thumb_y, 2, thumb_h);",
        ),
    ),
    "a 350-contact list needs measured text guard and a visible scroll position",
)

compact_renderer = between(uitask, "void renderCompactSettings", "void renderTonePicker")
check(
    "Compact settings use metric rows and full-row selection",
    has_all(
        compact_renderer,
        (
            "int line_h = display.getTextLineHeight();",
            "int row_y = 14 + line_h + 1;",
            "int row_h = line_h > 12 ? line_h : 12;",
            "uint8_t visible_rows = (display.height() - row_y) / row_h;",
            "display.fillRect(0, y, display.width() - (item_count > visible_rows ? 3 : 0), row_h);",
            "display.setColor(DisplayDriver::DARK);",
        ),
    ),
    "fixed 13px T096 rows clip real L glyphs and a single '>' is too weak a selection state",
)

appearance_picker = between(uitask, "void renderAppearancePicker", "void renderTonePicker")
check(
    "Font and theme choices are real scrollable list pickers",
    has_all(
        appearance_picker,
        (
            "getUiFontCount() : _task->getUiThemeCount()",
            "choice_count + 1",
            "getUiFontChoiceName(index)",
            "getUiThemeChoiceName(index)",
            "drawRichTextStaticEllipsized",
            "display.drawTextRightAlign(display.width() - right_guard, y, \"OK\");",
            "display.fillRect(display.width() - 2, thumb_y, 2, thumb_h);",
            '"Отмена"',
        ),
    ),
    "font/theme settings must open measured lists with active marker, Cancel and scrollbar",
)

gps_page = between(
    uitask,
    "} else if (_page == HomePage::GPS)",
    "#if UI_SENSORS_PAGE == 1",
)
check(
    "T114 GPS page fits the physical 240x135 framebuffer",
    has_all(
        gps_page,
        (
            "uint8_t gps_saved_font = uiPushCompactSettingsFont(display);",
            "int row_step = display.getTextLineHeight();",
            "if (row_step < 8) row_step = 8;",
            "int gps_top = display.height() - 4 * row_step;",
            "if (gps_top >= 14 && y > gps_top) y = gps_top;",
            "y += row_step;",
            "uiPopFont(display, gps_saved_font);",
        ),
    )
    and "y += 12;" not in gps_page,
    "fixed y=18/30/42/54 clips the longitude row in every public T114 font profile",
)

unread_class = between(uitask, "class MsgPreviewScreen", "void UITask::begin")
check(
    "Unread inbox selects exact stored messages and offers targeted actions",
    has_all(
        unread_class,
        (
            "char sender[62];",
            "uint32_t preview_id;",
            "MsgEntry opened_entry = {};",
            "opened_entry = unread[unreadIndexFromNewest(selectedOffset())];",
            "bool applyActionByGeneration(uint32_t generation, smartui::SyncAction action,",
            "return removePreviewById(id);",
            "_task->localMessageRead(opened_entry.generation);",
            "_task->localMessageSnooze(opened_entry.generation, 15UL * 60UL)",
            "_task->replyToIncomingMessage(opened_entry.sender_id, opened_entry.sender_id_len, opened_entry.sender)",
            '"Напомнить 15м"',
            "drawFittedUnreadText",
        ),
    )
    and "Notify: DM" not in unread_class
    and "snprintf(p->origin" not in unread_class
    and '"(CH2)' not in unread_class
    and '"(П)' not in unread_class
    and "(void)path_len;" in unread_class,
    "selection, reply, read and snooze must bind one stored identity, never a shifting list ordinal or the whole inbox",
)

unread_render = between(unread_class, "int render(DisplayDriver& display) override", "bool handleInput")
check(
    "Unread list and full-message detail use the compact font contract",
    "uiPushCompactSettingsFont(display)" in unread_render,
    "T114 unread must not inherit XXL; use the same compact font guard as other dense lists",
)

check(
    "Unread full-message scroll cannot paint over header or action footer",
    "draw && y >= top && y + line_h <= bottom" in between(unread_class, "int renderDetailText(", "int render(DisplayDriver&"),
    "body ink must fit completely inside the viewport between immutable sender identity and action rows",
)

check(
    "DM synchronization preserves local unread and binds notification state to one generation",
    has_all(
        uitask,
        (
            "if (direct_preview) {",
            "preview->addPreview(path_len, from_name, text, important_flags,",
            "generation, sender_id, sender_id_len);",
            "memcmp(a.sender_id, b.sender_id, a.sender_id_len) == 0",
            "snprintf(out, out_len, \"%s #%02X%02X\", entry.sender,",
            "if (num_unread < MAX_UNREAD_MSGS) num_unread++;",
            "_msgcount = preview->unreadPreviewCount();",
            "should_show_preview = should_show_preview && direct_preview;",
            "void UITask::messageTransferState(uint32_t generation, uint8_t flags,",
            "_ble_smart_notify_generation == generation",
            "_important_notify_generation == generation",
            "finishImportantNotify(false, false);",
        ),
    )
    and has_all(abstract_ui, (
        "enum class UIMessageTransferState : uint8_t",
        "virtual void messageTransferState(uint32_t generation, uint8_t flags,",
    ))
    and has_all(mymesh, (
        "nextUiMessageGeneration()",
        "offline_queue[offline_queue_len].ui_generation = ui_generation;",
        "_ui->messageTransferState(\n                ui_generation, ui_flags,",
        "UIMessageTransferState::queuedToCompanion",
    ))
    and has_all(mymesh_h, ("uint32_t ui_generation;", "uint8_t ui_flags;"))
    and "_ui->directMsgRead(" not in mymesh
    and "removeOldestPreview" not in between(uitask, "void UITask::directMsgRead(", "void UITask::newMsg(")
    and "direct_sync_debt" not in unread_class,
    "identity must survive duplicate names; transport acceptance is not human read; local selected read and eviction never become count-only companion acknowledgements",
)

night_handler = between(uitask, "void UITask::nightModeHandler", "void UITask::beginImportantNotify")
new_msg = between(uitask, "void UITask::newMsg", "void UITask::userLedHandler")
check(
    "Important messages preempt the modal night-mode prompt",
    has_all(
        night_handler + new_msg,
        (
            "_ble_smart_notify_flags != UI_MSG_FLAG_NONE || _popup_pending",
            "if (_msg_tone_active) return;",
            "if (_night_prompt_active && important_flags != UI_MSG_FLAG_NONE)",
            "closeNightPrompt(false, true);",
        ),
    ),
    "a pending or newly arrived DM must not remain hidden under a modal prompt that steals button input",
)

check(
    "Targeted send snapshots immutable channel/contact identity before confirmation",
    has_all(
        uitask + mymesh + mymesh_h,
        (
            "uint16_t quickTargetItemCount() const",
            "uint16_t quickTargetTotalCount() const",
            "bool MyMesh::getQuickReplyContact(uint16_t list_idx, ContactInfo& contact)",
            "candidate.type != ADV_TYPE_CHAT",
            "recipient == NULL || recipient->type != ADV_TYPE_CHAT",
            "captureQuickTargetIdentity()",
            "memcpy(_quick_target_contact_pubkey, contact.id.pub_key",
            "sendQuickReplyToChannelId(_quick_target_channel_id, _quick_keyboard_text)",
            "sendQuickReplyToContactPubKey(_quick_target_contact_pubkey, _quick_keyboard_text)",
            "lookupContactByPubKey(pub_key, PUB_KEY_SIZE)",
            "uint8_t recipient_pub_key[PUB_KEY_SIZE];",
            "memcpy(entry.recipient_pub_key, recipient_pub_key, PUB_KEY_SIZE);",
            "lookupContactByPubKey(expected_ack_table[i].recipient_pub_key, PUB_KEY_SIZE)",
        ),
    ),
    "a mutable sorted list must not redirect a confirmation to a different row; 350-contact navigation remains 16-bit and repeaters stay filtered",
)

check(
    "Exact SmartUI PS17 simulator covers every display contract and stress case",
    has_all(
        simulator,
        (
            "threshold 104",
            "threshold 92",
            "T114_SCALE_X = 1.875",
            "T114_SCALE_Y = 2.109375",
            "T114_Y_OFFSET = 1",
            "glyph_for",
            "(0, (0,))",
            "(350, (0, 349, 350))",
            "LONG_TYPED",
            "run_release_assertions",
            "make_t114_active_profiles",
            "render_t114_gps",
            "render_appearance_picker",
            "T114_SMARTUI_PS17_GPS_APPEARANCE_PHYSICAL_QA.png",
        ),
    ),
    "do not replace exact bitmap/driver QA with a generic TrueType 5x7 mock-up",
)

check(
    "Experimental keyboard explains action keys and confirms immutable recipient before send",
    has_all(uitask, ('"Выбрать адресата"', 'QR_KB_TEXT_KEY("Ё")',
                    '"Написать..."', 'if (_quick_confirm_open)',
                    '"#%02X%02X"', 'w - id_w - 8',
                    'row == 2 ? "Отправить" : "Назад"',
                    'QR_TARGET_CONTACT_HOME', 'QR_TARGET_INITIAL'))
    and has_all(simulator, ('render_send_confirmation', 'identity_full',
                           'keyboard_action_hint', 'hint_full', 'contact initial cursor')),
    "action preview differs from typed-tail preview; confirmation reserves full short ID and both actions",
)
check(
    "T114 simulation uses actual two-colour themes rather than independent RGB badges",
    has_all(simulator, ('t114_theme_colors', 'src/helpers/ui/ST7789Display.cpp',
                       'ST7789_THEME_FG', 'ST7789_THEME_BG', 'colors == {foreground, background}')),
    "a semantic RED/GREEN difference must not be promised on a one-bit TFT framebuffer",
)
check(
    "OLED QA verifies complete bottom row, required values, allocation and ink",
    has_all(oled_simulator, ('draw_firmware_gps', 'satellite badge', 'satellites',
                            'validate_clock_states', 'oled.validate_elements(required)',
                            'expected=message'))
    and has_all(read('tools/simulate_oled_128x64.py'),
                ('bbox overlap:', 'ink overlap:', 'required text', 'required element missing/blank')),
    "fit-only checks cannot silently drop mute, satellites, uptime or critical values",
)
check(
    "Paper temporal proof executes actual refresh policy and states its hardware limits",
    has_all(wireless_simulator, ('run_temporal_host', 'temporal_cpp', 'proof_limits'))
    and has_all(read('tools/ui_temporal_host.py'),
                ('void E213Display::endFrame()', 'static uint16_t uiMarqueeOffset(',
                 'change//every', 'panel BUSY', 'not reset on page entry')),
    "recording stubs prove CRC skip/count policy, not physical refresh duration or ghosting",
)

# The historical five-board tag stays immutable. Experimental.2 builds V3
# from the same revision as the other five boards, in its dedicated env.
v3_config = read("variants/heltec_v3/platformio.ini")
v3_addon = effective_ini_section(v3_config, "env:Heltec_v3_companion_radio_ble_smartui")
check(
    "V3 enables the shared UI in the seven-board publication",
    has_all(v3_addon, ("UI_V4_3_OLED_PROFILE=1", "UI_QUICK_REPLY_KEYBOARD=1",
                       "UI_COMPACT_SETTINGS_MENU=1", "UI_SMART_B11_EXTRAS=1",
                       "UI_UNREAD_DIRECT_ONLY=1", "SmartUI 0.25")),
    "V3 must use its separate SmartUI environment, not overwrite the stock target or historical release",
)
check(
    "V3 addon is GPS-less OLED without FEM and with optional tone disabled by default",
    has_all(v3_addon, ("-DENV_INCLUDE_GPS=1", "-D ENV_INCLUDE_GPS=0", "UI_PHONE_GPS=0", "UI_SOUND_SETTINGS_GROUP=1",
                       "UI_TONE_FALLBACK_TO_ALERT=0", "UI_OPTIONAL_NOTIFY_TONE=1", "PIN_MSG_TONE=-1",
                       "DEFAULT_NOTIFY_TONE_PIN=-1"))
    and "-D RADIO_FEM_RXGAIN" not in v3_addon
    and "defined(HELTEC_LORA_V3)" in read("src/helpers/ui/SSD1306Display.h"),
    "the compact five-style 128x64 renderer keeps GPS/FEM absent and external tone disconnected by default",
)
check(
    "V3 addon retains manual stable BLE PIN, real ADC and the established protection thresholds",
    has_all(v3_addon, ("UI_BLE_PIN_PAGE=1", "BLE_PIN_PERSIST_RANDOM=1",
                       "UI_ADC_MULTIPLIER_PAGE=1", "AUTO_SHUTDOWN_MILLIVOLTS=3200",
                       "LOW_BATTERY_SHUTDOWN_FLOOR_MILLIVOLTS=2700"))
    and "normalizeAdcMultiplier" in read("variants/heltec_v3/HeltecV3Board.h"),
    "V3 shares the real ADC-capable board implementation; UI presence is not an electrical calibration proof",
)
check(
    "V3 addon QA checks all five real OLED styles and explicit V3 screenshots",
    has_all(read("tools/simulate_heltec_v3_smartui_qa.py"),
            ("source_contract", "zip(make_profiles()[\"OLED\"],STYLES)",
             "render_send_confirmation", "root_menu", "identity_full", "hint_full",
             "HELTEC_V3_SMARTUI_UI_MATRIX.png", "qa_outputs/v3-addon")),
    "the addon must exercise its GPS-less clock, keyboard, recipients and capability-correct settings",
)

passed = sum(result.ok for result in results)
failed = len(results) - passed
print(f"SmartUI 0.25 seven-board contract audit: {passed} passed, {failed} failed")
for result in results:
    print(f"[{'PASS' if result.ok else 'FAIL'}] {result.label}")
    if not result.ok:
        print(f"       {result.detail}")

raise SystemExit(1 if failed else 0)
