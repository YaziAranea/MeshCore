#include "T114Board.h"

#include <Arduino.h>
#include <Wire.h>

// Heltec MeshNode-T114 schematics V2.0/V2.1: U6 is on VDD_3V3;
// P1.05 is TX_GPS (U7 to P3), not an SX1262 power switch.
// A custom target with a separate switch must keep GPS pins free.
#if defined(SX126X_POWER_EN) && SX126X_POWER_EN >= 0
static_assert(SX126X_POWER_EN != PIN_GPS_TX && SX126X_POWER_EN != PIN_GPS_RX &&
              SX126X_POWER_EN != GPS_EN && SX126X_POWER_EN != GPS_RESET,
              "T114 GPS pins cannot be used as SX126X_POWER_EN");
#endif

#ifdef NRF52_POWER_MANAGEMENT
// Static configuration for power management
// Values come from variant.h defines
const PowerMgtConfig power_config = {
  .lpcomp_ain_channel = PWRMGT_LPCOMP_AIN,
  .lpcomp_refsel = PWRMGT_LPCOMP_REFSEL,
  .voltage_bootlock = PWRMGT_VOLTAGE_BOOTLOCK
};

void T114Board::initiateShutdown(uint8_t reason) {
#if ENV_INCLUDE_GPS == 1
  pinMode(GPS_EN, OUTPUT);
  digitalWrite(GPS_EN, LOW);
#endif
#if defined(SX126X_POWER_EN) && SX126X_POWER_EN >= 0
  digitalWrite(SX126X_POWER_EN, LOW);
#endif

  bool enable_lpcomp = (reason == SHUTDOWN_REASON_LOW_VOLTAGE ||
                        reason == SHUTDOWN_REASON_BOOT_PROTECT);
  pinMode(PIN_BAT_CTL, OUTPUT);
  digitalWrite(PIN_BAT_CTL, enable_lpcomp ? HIGH : LOW);

  if (enable_lpcomp) {
    configureVoltageWake(power_config.lpcomp_ain_channel, power_config.lpcomp_refsel);
  }

  enterSystemOff(reason);
}
#endif // NRF52_POWER_MANAGEMENT

void T114Board::begin() {
  NRF52BoardDCDC::begin();

  pinMode(PIN_VBAT_READ, INPUT);

#if defined(PIN_BOARD_SDA) && defined(PIN_BOARD_SCL)
  Wire.setPins(PIN_BOARD_SDA, PIN_BOARD_SCL);
#endif

  Wire.begin();

#ifdef P_LORA_TX_LED
  pinMode(P_LORA_TX_LED, OUTPUT);
  digitalWrite(P_LORA_TX_LED, HIGH);
#endif

#if defined(SX126X_POWER_EN) && SX126X_POWER_EN >= 0
  pinMode(SX126X_POWER_EN, OUTPUT);
#endif
#ifdef NRF52_POWER_MANAGEMENT
  // Check before enabling any optional external supply.
  checkBootVoltage(&power_config);
#endif
#if defined(SX126X_POWER_EN) && SX126X_POWER_EN >= 0
  digitalWrite(SX126X_POWER_EN, HIGH);
#endif
  delay(10); // preserve the board's radio startup delay
}