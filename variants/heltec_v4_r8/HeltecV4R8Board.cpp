#include "HeltecV4R8Board.h"
#include <helpers/BoardLedControl.h>
#include <driver/gpio.h>

void HeltecV4R8Board::begin() {
  ESP32Board::begin();

  // GPIO40 is digital-only, unlike the RTC-capable FEM control pins.
  gpio_deep_sleep_hold_dis();
  gpio_hold_dis((gpio_num_t)PIN_VEXT_EN);
  periph_power.begin();
  periph_power.claim();  // R8 VEXT also feeds the LoRa antenna boost rail.

  fem_rxps_gate.begin();
  loRaFEMControl.init();

#ifdef PIN_TOUCH_RST
  pinMode(PIN_TOUCH_RST, OUTPUT);
  digitalWrite(PIN_TOUCH_RST, HIGH);
  delay(10);
  digitalWrite(PIN_TOUCH_RST, LOW);
  delay(100);
  digitalWrite(PIN_TOUCH_RST, HIGH);
#endif

  esp_reset_reason_t reason = esp_reset_reason();
  if (reason == ESP_RST_DEEPSLEEP) {
    long wakeup_source = esp_sleep_get_ext1_wakeup_status();
    if (wakeup_source & (1 << P_LORA_DIO_1)) {
      startup_reason = BD_STARTUP_RX_PACKET;
    }

    rtc_gpio_hold_dis((gpio_num_t)P_LORA_NSS);
    rtc_gpio_deinit((gpio_num_t)P_LORA_DIO_1);
  }
}

void HeltecV4R8Board::onBeforeTransmit(void) {
  digitalWrite(P_LORA_TX_LED, meshcoreBoardLedsEnabled() ? HIGH : LOW);
  loRaFEMControl.setTxModeEnable();
}

void HeltecV4R8Board::onBeforeLightSleep() {
  fem_rxps_gate.beforeSleep(loRaFEMControl.isLnaCanControl(), isLoRaFemLnaEnabled());
}

void HeltecV4R8Board::onAfterLightSleep(bool slept) {
  fem_rxps_gate.afterSleep(slept);
}

void HeltecV4R8Board::onAfterTransmit(void) {
  digitalWrite(P_LORA_TX_LED, LOW);
  loRaFEMControl.setRxModeEnable();
}

void HeltecV4R8Board::attachDynamicPrefs(KeyValueStore* prefs) {
  // The FEM LNA state is restored by the caller; only the RXPS gate reads here.
  fem_rxps_gate.attachPrefs(prefs);
}

bool HeltecV4R8Board::handleCommand(const char* command, uint32_t sender_timestamp, char* reply) {
  (void)sender_timestamp;
  return fem_rxps_gate.handleCommand(command, reply, loRaFEMControl.isLnaCanControl(), isLoRaFemLnaEnabled());
}

void HeltecV4R8Board::shutdownPeripherals() {
  ESP32Board::shutdownPeripherals();

  // Called only for explicit deep sleep/power-off, after LoRa and GPS stop.
  // Keep the permanent Vext claim while awake, including display-off and
  // automatic light sleep: this rail also supplies the FEM regulator.
  loRaFEMControl.setSleepModeEnable();
  rtc_gpio_hold_en((gpio_num_t)P_LORA_KCT8103L_PA_CSD);
  digitalWrite(P_LORA_PA_POWER, LOW);
  rtc_gpio_hold_en((gpio_num_t)P_LORA_PA_POWER);
  periph_power.release();
  gpio_hold_en((gpio_num_t)PIN_VEXT_EN);
  gpio_deep_sleep_hold_en();
}

uint16_t HeltecV4R8Board::getBattMilliVolts() {
  analogReadResolution(12);

  uint32_t raw = 0;
  for (int i = 0; i < 8; i++) {
    raw += analogReadMilliVolts(PIN_VBAT_READ);
  }
  raw = raw / 8;

  return mesh::saturatingBatteryMilliVolts(adc_mult * raw);
}

bool HeltecV4R8Board::setLoRaFemLnaEnabled(bool enable) {
#if defined(RADIO_FEM_RXGAIN) && (RADIO_FEM_RXGAIN == 0)
  enable = false;
#endif
  loRaFEMControl.setLNAEnable(enable);
  loRaFEMControl.setRxModeEnable();
  return true;
}

const char* HeltecV4R8Board::getManufacturerName() const {
#ifdef HELTEC_V4_R8_TFT
  return "Heltec V4 R8 TFT";
#else
  return "Heltec V4 R8 OLED";
#endif
}
