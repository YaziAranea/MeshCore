#!/usr/bin/env python3
"""Run the T114 power paths with host GPIO stubs, not a physical board."""
from pathlib import Path
import re
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
BOARD = ROOT / "variants/heltec_t114"

STUB = r'''#pragma once
#include <cassert>
#include <cstdint>
#include "variant.h"
static_assert(PIN_SERIAL1_RX == 37 && PIN_GPS_TX == PIN_SERIAL1_RX, "T114 TX_GPS");
static_assert(PIN_SERIAL1_TX == 39 && PIN_GPS_RX == PIN_SERIAL1_TX, "T114 RX_GPS");
enum { INPUT, OUTPUT, LOW=0, HIGH=1, PIN_VBAT_READ=4, PIN_BAT_CTL=6,
       SHUTDOWN_REASON_LOW_VOLTAGE=2, SHUTDOWN_REASON_BOOT_PROTECT=3 };
static bool checked, powered_off;
static unsigned elapsed;
void pinMode(int pin, int) { assert(pin != PIN_GPS_TX && pin != PIN_GPS_RX); }
void digitalWrite(int pin, int) { assert(pin != PIN_GPS_TX && pin != PIN_GPS_RX); }
void delay(unsigned ms) { elapsed += ms; }
struct { void begin() {} } Wire;
struct PowerMgtConfig { int lpcomp_ain_channel, lpcomp_refsel, voltage_bootlock; };
struct NRF52BoardDCDC { void begin() {} };
struct T114Board : NRF52BoardDCDC {
  void begin();
  void initiateShutdown(uint8_t);
  void checkBootVoltage(const PowerMgtConfig*) { checked=true; }
  void configureVoltageWake(int, int) {}
  void enterSystemOff(uint8_t) { powered_off=true; }
};
'''
TEST = r'''
int main() {
  T114Board b;
  b.begin();
  assert(elapsed >= 10);
#ifdef NRF52_POWER_MANAGEMENT
  assert(checked);
  b.initiateShutdown(SHUTDOWN_REASON_LOW_VOLTAGE);
  assert(powered_off);
#else
  assert(!checked && !powered_off);
#endif
}
'''


def main():
    ini = (BOARD / "platformio.ini").read_text(encoding="utf-8")
    headless = (ROOT / "platformio.smartui-headless.ini").read_text(encoding="utf-8")
    profile = headless.split("[env:SmartUI_T114_headless]", 1)[1].split("[env:", 1)[0]
    assert "extends = env:Heltec_t114_companion_radio_ble" in profile
    flags = re.findall(r"^\s*-D\s*(\w+)=([0-9]+)\b", ini + profile, re.M)
    assert ("PIN_GPS_TX", "37") in flags and ("PIN_GPS_RX", "39") in flags
    assert not any(key == "SX126X_POWER_EN" for key, _ in flags)
    pinmap = (BOARD / "variant.cpp").read_text(encoding="utf-8")
    pins = pinmap.split("g_ADigitalPinMap[] = {", 1)[1].split("};", 1)[0]
    assert [int(x, 0) for x in pins.split(",") if x.strip()][37:40] == [37, 38, 39]

    with tempfile.TemporaryDirectory(prefix="t114-gpio-") as raw:
        folder = Path(raw)
        for name in ("WVariant.h", "Arduino.h", "Wire.h"):
            (folder / name).touch()
        (folder / "T114Board.h").write_text(STUB, encoding="utf-8")
        shutil.copyfile(BOARD / "variant.h", folder / "variant.h")
        source = (BOARD / "T114Board.cpp").read_text(encoding="utf-8")
        (folder / "test.cpp").write_text(source + "\n" + TEST, encoding="utf-8")
        compiler = [] if shutil.which("g++") else ["wsl", "--exec"]
        build = [*compiler, "g++", "-std=gnu++17", "-I.", "-Wall", "-Wextra", "-Werror",
                 "-DP_LORA_TX_LED=35", "test.cpp", "-o", "check"]
        for extra in ([], ["-DENV_INCLUDE_GPS=1"], ["-DSX126X_POWER_EN=-1"],
                      ["-DENV_INCLUDE_GPS=1", "-DSMARTUI_HEADLESS=1", "-DNRF52_POWER_MANAGEMENT"]):
            subprocess.run([*build, *extra], cwd=folder, check=True, timeout=30)
            subprocess.run([*compiler, "./check"], cwd=folder, check=True, timeout=10)
        for pin in (21, 37, 38, 39):
            result = subprocess.run([*build, f"-DSX126X_POWER_EN={pin}"], cwd=folder,
                                    capture_output=True, text=True, timeout=30)
            assert result.returncode != 0 and "T114 GPS" in result.stderr, result.stderr
    print("PASS T114: UART ownership on boot/shutdown and stale GPS pin overrides rejected")


if __name__ == "__main__":
    main()
