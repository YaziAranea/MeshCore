#include <Arduino.h>   // needed for PlatformIO
#include <Mesh.h>
#include "MyMesh.h"
#include <helpers/SmartUiBuildInfo.h>

#ifndef SMARTUI_HEADLESS
  #define SMARTUI_HEADLESS 0
#endif

#ifdef ESP32_PLATFORM
#include "esp_pm.h"
#include "esp_bt.h"
#include <helpers/SmartUiSleepPolicy.h>
#include <helpers/PowerSaving.h>
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
static esp_pm_lock_handle_t companion_sleep_lock = nullptr;
static bool companion_sleep_lock_held = false;
static bool companion_wifi_awake = false;
#endif
#endif

#if defined(ENABLE_WIFI_INTERFACE) && defined(ENABLE_ESP_MDNS)
#define HAS_ESP_MDNS
#include <ESPmDNS.h>
#endif

// Believe it or not, this std C function is busted on some platforms!
static uint32_t _atoi(const char* sp) {
  uint32_t n = 0;
  while (*sp && *sp >= '0' && *sp <= '9') {
    n *= 10;
    n += (*sp++ - '0');
  }
  return n;
}

// interface manager
#include <helpers/MultiSerialInterface.h>
MultiSerialInterface interface_manager;

#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  #include "ConnectionController.h"
  #include "DeviceSettings.h"
  #include "AdcCalibrationService.h"
  #include "SmartUiCliSettings.h"
  #include "RadioSettings.h"
  #include "MeshCoreCli.h"
  #include "RemoteCliPermissions.h"
  #include "CoreSettingsCommands.h"
  #include "SmartUiConsoleCommands.h"
  #include "SmartUiSync.h"
#endif

// include bluetooth interface
#if defined(BLE_PIN_CODE)
  #ifdef ESP32
    // include esp32 bluetooth interface
    #include <helpers/esp32/SerialBLEInterface.h>
    SerialBLEInterface bluetooth_interface;
  #elif defined(NRF52_PLATFORM)
    // include nrf52 bluetooth interface
    #include <helpers/nrf52/SerialBLEInterface.h>
    SerialBLEInterface bluetooth_interface;
  #elif defined(RP2040_PLATFORM)
    #include <helpers/rp2040/SerialBLEInterface.h>
    SerialBLEInterface bluetooth_interface;
  #else
    #error "SerialBLEInterface is not defined for this platform"
  #endif
#endif

// include wifi interface
#if defined(ENABLE_WIFI_INTERFACE) || defined(WIFI_SSID) || \
    (defined(ESP32) && defined(SMARTUI_CONNECTION_SELECTOR) && \
     SMARTUI_CONNECTION_SELECTOR)
  #ifndef WIFI_SSID
    #define WIFI_SSID ""
  #endif
  #ifndef WIFI_PWD
    #define WIFI_PWD ""
  #endif
  #ifndef TCP_PORT
    #define TCP_PORT 5000
  #endif
  #ifndef WIFI_RETRY_INTERVAL
    #if defined(RP2040_PLATFORM)
      #define WIFI_RETRY_INTERVAL 30000
    #else
      #define WIFI_RETRY_INTERVAL 10000
    #endif
  #endif
  #ifndef WIFI_RETRY_TIMEOUT
    #define WIFI_RETRY_TIMEOUT 5000
  #endif
  #if defined(ESP32) || defined(RP2040_PLATFORM)
    #include <helpers/wifi/SerialWifiInterface.h>
    SerialWifiInterface wifi_interface;
  #else
    #error "SerialWifiInterface is not defined for this platform"
  #endif
#endif

// include usb interface
#if defined(ENABLE_USB_INTERFACE)
  #include <helpers/ArduinoSerialInterface.h>
  ArduinoSerialInterface usb_serial_interface;
#endif

// include ethernet interface
#if defined(ETHERNET_ENABLED)
  #include <helpers/ethernet/EthernetInterface.h>
  ETHERNET_CLASS ethernet_interface;
#endif

// include hardware serial interface
#if defined(SERIAL_RX)
  #include <helpers/ArduinoSerialInterface.h>
  ArduinoSerialInterface hardware_serial_interface;
  HardwareSerial companion_serial(1);
#endif

// platform file system
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  #include <InternalFileSystem.h>
  #if defined(NRF52_PLATFORM)
    #include <helpers/nrf52/SafeLittleFsMount.h>
    #include <helpers/nrf52/SafeNrf52FlashRegion.h>
    static smartui::Nrf52FlashCacheLock shared_flash_cache_lock;
    static smartui::SafeNrf52FlashRegion internal_storage_region(
        smartui::SafeNrf52FlashRegion::kInternalStart,
        smartui::SafeNrf52FlashRegion::kInternalSize, shared_flash_cache_lock);
  #endif
  #if defined(QSPIFLASH)
    #include <CustomLFS_QSPIFlash.h>
    DataStore store(InternalFS, QSPIFlash, rtc_clock);
  #else
    #if defined(EXTRAFS)
      #include <CustomLFS.h>
      CustomLFS ExtraFS(0xD4000, 0x19000, 128);
      #if defined(NRF52_PLATFORM)
        static smartui::SafeNrf52FlashRegion extra_storage_region(
            0xD4000, 0x19000, shared_flash_cache_lock);
      #endif
      DataStore store(InternalFS, ExtraFS, rtc_clock);
    #else
      DataStore store(InternalFS, rtc_clock);
    #endif
  #endif
#elif defined(RP2040_PLATFORM)
  #include <LittleFS.h>
  DataStore store(LittleFS, rtc_clock);
#elif defined(ESP32)
  #include <SPIFFS.h>
  DataStore store(SPIFFS, rtc_clock);
#endif

/* GLOBAL OBJECTS */
// ui_task is defined by the variant's target.cpp (declared in target.h).
#if defined(DISPLAY_CLASS) && defined(HELTEC_WIRELESS_PAPER)
  static bool paper_display_attached = false;
#endif

StdRNG fast_rng;
SimpleMeshTables tables;
MyMesh the_mesh(radio_driver, fast_rng, rtc_clock, tables, store
   #ifdef DISPLAY_CLASS
      , &ui_task
   #endif
);

#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
static smartui::DeviceSettings device_settings;
// Separate preview-token domains for the service console and Companion CLI.
static smartui::DeviceSettings cli_device_settings;
static smartui::RadioSettings radio_settings;
static smartui::AdcCalibrationService adc_calibration_service;
static smartui::MeshCoreCli meshcore_cli;
enum DeviceSettingEffect : uint8_t {
  EFFECT_ADC = 1, EFFECT_GPS = 2, EFFECT_LED = 4,
  EFFECT_LNA = 8, EFFECT_PA = 16, EFFECT_NOTIFY = 32,
  EFFECT_PRESENTATION = 64, EFFECT_PINS = 128,
};
static uint8_t device_setting_effects = 0;

static smartui::DeviceSettingsState readDeviceSettings() {
  const NodePrefs& p = *the_mesh.getNodePrefs();
  smartui::DeviceSettingsState s;
  s.adc_override = p.adc_multiplier;
  s.notify_mode = p.notify_mode;
  s.important_notify_mode = p.important_notify_mode;
  s.sound_quiet = p.buzzer_quiet;
  s.vibe_quiet = p.vibe_quiet;
  s.volume = p.notify_tone_volume;
  s.melody = p.notify_tone_id;
  s.melody_dm = p.notify_tone_dm_id;
  s.melody_mention = p.notify_tone_mention_id;
  s.melody_system = p.notify_tone_system_id;
  s.board_led = p.board_leds_enabled;
  s.unread_led = p.unread_led_enabled;
  s.gps = p.gps_enabled;
  s.gps_source = p.gps_source;
  s.battery_protection = p.low_battery_shutdown_enabled;
  s.muted = p.notifications_muted;
  s.night_quiet = p.night_quiet_active;
  s.profile = p.smart_profile_id;
  s.agc_reset = p.agc_reset_enabled;
  s.fem_lna = p.radio_fem_rxgain;
  s.fem_pa = p.radio_fem_txgain;
  s.bridge = p.notify_tone_bridge_enabled;
  s.led_pin = p.notify_gpio_pin;
  s.tone_pin = p.notify_tone_pin;
  s.vibe_pin = p.notify_vibe_pin;
  s.tone_8bit = p.notify_tone_8bit_enabled;
  s.high_drive = p.notify_tone_high_drive_enabled;
  s.resonance_hz = p.notify_tone_resonance_hz;
  s.offline_dm_led = p.offline_dm_led_enabled;
  s.ble_dm_led = p.ble_dm_led_enabled;
  s.msg_popup = p.msg_popup_enabled;
  s.ui_font = p.ui_font;
  s.ui_theme = p.ui_theme;
  s.ui_top_color = p.ui_top_color;
  s.ui_bottom_color = p.ui_bottom_color;
  s.backlight_timeout = p.backlight_timeout_idx;
  s.gps_interval = p.gps_interval;
  s.advert_location = p.advert_loc_policy;
#ifdef DISPLAY_CLASS
  s.ui_font = ui_task.getUiFontChoiceIndex();
#endif
  return s;
}

static void writeDeviceSettings(const smartui::DeviceSettingsState& s) {
  NodePrefs& p = *the_mesh.getNodePrefs();
  // Recomputed on each candidate/rollback. Persistence failure never applies
  // these effects. Unrelated changes must not restart radio RX or AGC work.
  device_setting_effects = 0;
  if (p.adc_multiplier != s.adc_override) device_setting_effects |= EFFECT_ADC;
  if (p.gps_enabled != s.gps || p.gps_source != s.gps_source || p.gps_interval != s.gps_interval)
    device_setting_effects |= EFFECT_GPS;
  if (p.board_leds_enabled != s.board_led) device_setting_effects |= EFFECT_LED;
  if (p.radio_fem_rxgain != s.fem_lna) device_setting_effects |= EFFECT_LNA;
  if (p.radio_fem_txgain != s.fem_pa) device_setting_effects |= EFFECT_PA;
  if (p.notify_mode != s.notify_mode || p.important_notify_mode != s.important_notify_mode ||
      p.buzzer_quiet != s.sound_quiet || p.vibe_quiet != s.vibe_quiet ||
      p.notify_tone_volume != s.volume || p.notify_tone_id != s.melody ||
      p.notify_tone_dm_id != s.melody_dm || p.notify_tone_mention_id != s.melody_mention ||
      p.notify_tone_system_id != s.melody_system || p.unread_led_enabled != s.unread_led ||
      p.notifications_muted != s.muted || p.night_quiet_active != s.night_quiet ||
      p.notify_tone_8bit_enabled != s.tone_8bit || p.notify_tone_high_drive_enabled != s.high_drive ||
      p.notify_tone_resonance_hz != s.resonance_hz || p.offline_dm_led_enabled != s.offline_dm_led ||
      p.ble_dm_led_enabled != s.ble_dm_led)
    device_setting_effects |= EFFECT_NOTIFY;
  uint8_t stored_font = s.ui_font;
#ifdef DISPLAY_CLASS
  stored_font = ui_task.storedUiFontChoice(s.ui_font);
#endif
  if (p.notify_gpio_pin != s.led_pin || p.notify_tone_pin != s.tone_pin || p.notify_vibe_pin != s.vibe_pin)
    device_setting_effects |= EFFECT_PINS;
  if (p.ui_font != stored_font || p.ui_theme != s.ui_theme || p.ui_top_color != s.ui_top_color ||
      p.ui_bottom_color != s.ui_bottom_color || p.backlight_timeout_idx != s.backlight_timeout ||
      p.msg_popup_enabled != s.msg_popup) device_setting_effects |= EFFECT_PRESENTATION;
  p.adc_multiplier = s.adc_override;
  p.notify_mode = s.notify_mode;
  p.important_notify_mode = s.important_notify_mode;
  p.buzzer_quiet = s.sound_quiet;
  p.vibe_quiet = s.vibe_quiet;
  p.notify_tone_volume = s.volume;
  p.notify_tone_id = s.melody;
  p.notify_tone_dm_id = s.melody_dm;
  p.notify_tone_mention_id = s.melody_mention;
  p.notify_tone_system_id = s.melody_system;
  p.board_leds_enabled = s.board_led;
  p.unread_led_enabled = s.unread_led;
  p.gps_enabled = s.gps;
  p.gps_source = s.gps_source;
  p.low_battery_shutdown_enabled = s.battery_protection;
  p.notifications_muted = s.muted;
  p.night_quiet_active = s.night_quiet;
  p.smart_profile_id = s.profile;
  p.agc_reset_enabled = s.agc_reset;
  p.radio_fem_rxgain = s.fem_lna;
  p.radio_fem_txgain = s.fem_pa;
  p.notify_gpio_pin = s.led_pin;
  p.notify_tone_pin = s.tone_pin;
  p.notify_vibe_pin = s.vibe_pin;
  p.notify_tone_8bit_enabled = s.tone_8bit;
  p.notify_tone_high_drive_enabled = s.high_drive;
  p.notify_tone_resonance_hz = s.resonance_hz;
  p.offline_dm_led_enabled = s.offline_dm_led;
  p.ble_dm_led_enabled = s.ble_dm_led;
  p.msg_popup_enabled = s.msg_popup;
  p.ui_font = stored_font;
  p.ui_theme = s.ui_theme;
  p.ui_top_color = s.ui_top_color;
  p.ui_bottom_color = s.ui_bottom_color;
  p.backlight_timeout_idx = s.backlight_timeout;
  p.gps_interval = s.gps_interval;
  p.advert_loc_policy = s.advert_location;
}

static smartui::DeviceSettingsCaps deviceSettingsCapabilities() {
  smartui::DeviceSettingsCaps c;
  c.agc_reset = the_mesh.supportsPeriodicAgcReset();
  c.fem_lna = board.canControlLoRaFemLna();
  c.fem_pa = board.canControlLoRaFemPaGain();
#ifdef ADC_MULTIPLIER
  c.adc_default = ADC_MULTIPLIER;
  c.adc = c.adc_default > 0 && board.getAdcMultiplier() > 0;
  c.adc_service = c.adc && board.supportsConfirmedUsbPower();
#endif
#ifdef DISPLAY_CLASS
  c.display = ui_task.hasDisplay();
  c.bridge = ui_task.supportsNotifyToneBridge();
  c.sound = ui_task.getNotifyTonePin() >= 0;
  c.unread_led = ui_task.getNotifyLedPin() >= 0;
  c.vibration = ui_task.getNotifyVibePin() >= 0;
#if UI_NOTIFY_ONLY_IMPORTANT_MESSAGES == 1
  c.effective_notify_mode = ui_task.getImportantNotifyMode();
#else
  c.effective_notify_mode = ui_task.getNotifyMode();
#endif
  c.melody_max = ui_task.getNotifyToneCount() ? ui_task.getNotifyToneCount() - 1 : 0;
  ui_task.describeDeviceSettings(c);
#if defined(PIN_STATUS_LED) && PIN_STATUS_LED >= 0
  c.unread_led = true;
#endif
#if defined(AUTO_SHUTDOWN_MILLIVOLTS) && AUTO_SHUTDOWN_MILLIVOLTS > 0
  c.battery_protection = true;
#endif
#endif
#if (defined(PIN_LED) && PIN_LED >= 0) || (defined(LED_BUILTIN) && LED_BUILTIN >= 0) || \
    (defined(PIN_STATUS_LED) && PIN_STATUS_LED >= 0) || (defined(P_LORA_TX_LED) && P_LORA_TX_LED >= 0)
  c.board_led = true;
#endif
#if ENV_INCLUDE_GPS == 1
  c.gps = sensors.getLocationProvider() != nullptr;
#endif
  return c;
}

static bool saveDeviceSettings() {
  // savePrefs refreshes location fields too. Restore those incidental RAM
  // changes if persistence fails, in addition to the service's small snapshot.
  NodePrefs& prefs = *the_mesh.getNodePrefs();
  const double latitude = prefs.node_lat;
  const double longitude = prefs.node_lon;
  if (the_mesh.savePrefs()) return true;
  prefs.node_lat = latitude;
  prefs.node_lon = longitude;
  return false;
}
static uint16_t deviceBatteryMilliVolts() { return board.getBattMilliVolts(); }
static bool deviceBatteryCalibrationSample(uint16_t& millivolts, float& multiplier,
                                           uint32_t& age_ms) {
  return board.getBatteryCalibrationSample(millivolts, multiplier, age_ms);
}
static float deviceAdcMultiplier() { return board.getAdcMultiplier(); }
static uint32_t deviceSettingsMillis() { return static_cast<uint32_t>(millis()); }
static bool deviceSettingsPinAllowed(const char* key, int pin) {
#ifdef DISPLAY_CLASS
  return ui_task.isDeviceSettingsPinAllowed(key, pin);
#else
  (void)key; (void)pin; return false;
#endif
}
static void deviceSettingsPinOptions(const char* key, char* out, size_t capacity) {
#ifdef DISPLAY_CLASS
  ui_task.deviceSettingsPinOptions(key, out, capacity);
#else
  (void)key; snprintf(out, capacity, "-");
#endif
}
static int deviceSettingsPinValue(const char* key) {
#ifdef DISPLAY_CLASS
  if (strcmp(key, "led_pin") == 0) return ui_task.getNotifyLedPin();
  if (strcmp(key, "tone_pin") == 0) return ui_task.getNotifyTonePin();
  if (strcmp(key, "vibe_pin") == 0) return ui_task.getNotifyVibePin();
#else
  (void)key;
#endif
  return -1;
}

static bool adcServiceUsbLinkPresent() {
#if defined(NRF52_PLATFORM) && defined(ENABLE_USB_INTERFACE)
  return Serial.dtr();
#else
  return false;  // No reliable VBUS/session contract on these targets yet.
#endif
}

static bool adcServiceOwnerConnected(smartui::AdcCalibrationService::Owner owner) {
  if (!adcServiceUsbLinkPresent()) return false;
  if (owner == smartui::AdcCalibrationService::Owner::USB_CONSOLE)
    return connection_controller.status().usbConsoleEnabled;
  return owner == smartui::AdcCalibrationService::Owner::USB_COMPANION &&
      interface_manager.getSelectedInterface() == InterfaceType::USB &&
      interface_manager.isInterfaceConnected(InterfaceType::USB);
}

static uint32_t adcServiceSession(smartui::AdcCalibrationService::Owner owner) {
  return owner == smartui::AdcCalibrationService::Owner::USB_COMPANION ?
      interface_manager.getSessionGeneration() : 0;
}

static void serviceAdcCalibrationWindow() {
  const auto owner = adc_calibration_service.owner();
  if (owner == smartui::AdcCalibrationService::Owner::NONE) {
#ifdef DISPLAY_CLASS
    ui_task.setAdcCalibrationServiceActive(false);
#endif
    return;
  }
  const bool active = adc_calibration_service.update(millis(),
      board.isUsbPowerConfirmed(), adcServiceOwnerConnected(owner),
      adcServiceSession(owner), connection_controller.deviceApiWritesAllowed());
#ifdef DISPLAY_CLASS
  ui_task.setAdcCalibrationServiceActive(active);
#endif
}

void stopSmartUiAdcCalibrationService() {
  adc_calibration_service.stop();
  serviceAdcCalibrationWindow();
}

static void handleAdcService(smartui::AdcCalibrationService::Owner requester,
                             const char* action, char* reply, size_t capacity,
                             bool writable) {
  serviceAdcCalibrationWindow();
  const bool supported = deviceSettingsCapabilities().adc_service;
  const bool external = board.isUsbPowerConfirmed();
  if (strcmp(action, "stop") == 0) stopSmartUiAdcCalibrationService();
  else if (strcmp(action, "start") == 0) {
    const auto result = adc_calibration_service.start(millis(), supported, writable,
        external, adcServiceOwnerConnected(requester), requester, adcServiceSession(requester));
    if (result != smartui::AdcCalibrationService::Result::OK) {
      using Result = smartui::AdcCalibrationService::Result;
      const char* error = result == Result::READONLY ? "readonly" :
          result == Result::UNSUPPORTED ? "unsupported" :
          result == Result::USB_REQUIRED ? "usb_required" : "busy";
      snprintf(reply, capacity, "ERR settings %s", error);
      return;
    }
  }
  serviceAdcCalibrationWindow();
  const uint32_t remaining = adc_calibration_service.remaining(millis());
  snprintf(reply, capacity,
      "OK settings adc_service supported=%u active=%u remaining_ms=%lu external=%u",
      supported ? 1U : 0U, remaining ? 1U : 0U,
      static_cast<unsigned long>(remaining), external ? 1U : 0U);
}

static void consoleAdcService(const char* action, char* reply, size_t capacity, bool writable) {
  handleAdcService(smartui::AdcCalibrationService::Owner::USB_CONSOLE,
                  action, reply, capacity, writable);
}

static void companionAdcService(const char* action, char* reply, size_t capacity, bool writable) {
  // A BLE/TCP client remains remote even when someone plugs a USB power cable in.
  const auto owner = interface_manager.getSelectedInterface() == InterfaceType::USB ?
      smartui::AdcCalibrationService::Owner::USB_COMPANION :
      smartui::AdcCalibrationService::Owner::NONE;
  handleAdcService(owner, action, reply, capacity, writable);
}
static void applyDeviceSettings(bool battery_changed) {
  const NodePrefs& p = *the_mesh.getNodePrefs();
  const uint8_t effects = device_setting_effects;
  device_setting_effects = 0;
  if (effects & EFFECT_ADC) board.setAdcMultiplier(p.adc_multiplier);
  if (effects & EFFECT_LED) meshcoreSetBoardLedsEnabled(p.board_leds_enabled != 0);
  if (effects & EFFECT_LNA) board.setLoRaFemLnaEnabled(p.radio_fem_rxgain != 0);
  if (effects & EFFECT_PA) board.setLoRaFemPaGainEnabled(p.radio_fem_txgain != 0);
#if ENV_INCLUDE_GPS == 1
  if (effects & EFFECT_GPS) the_mesh.applyGpsPrefs();
#endif
#ifdef DISPLAY_CLASS
  if (effects & EFFECT_PINS) ui_task.applyDeviceSettingsPins();
  if (effects & EFFECT_PRESENTATION) ui_task.applyDeviceSettingsAppearance();
  if (battery_changed || (effects & (EFFECT_NOTIFY | EFFECT_LED)))
    ui_task.applyDeviceSettingsRuntime(battery_changed);
#else
  (void)battery_changed;
#endif
}
static void testDeviceNotification() {
#ifdef DISPLAY_CLASS
  ui_task.previewNotifyMode();
#endif
}
static smartui::SoundPreviewResult previewDeviceSound() {
#ifdef DISPLAY_CLASS
  return ui_task.previewSavedMelody();
#else
  return smartui::SoundPreviewResult::UNSUPPORTED;
#endif
}
static smartui::NightQuietResult setDeviceNightQuiet(bool enabled) {
#ifdef DISPLAY_CLASS
  return ui_task.setNightQuiet(enabled);
#else
  (void)enabled;
  return smartui::NightQuietResult::UNSUPPORTED;
#endif
}
static bool handleCompanionDeviceSettings(const char* command, char* reply,
                                          size_t capacity, bool allow_mutation) {
  if (smartui::handleCoreSettingsCommand(command, reply, capacity, allow_mutation,
      meshcore_cli, the_mesh.getNodePrefs()->node_name, MAX_LORA_TX_POWER)) return true;
  if (radio_settings.handle(command, reply, capacity, allow_mutation)) return true;
  if (strncmp(command, "settings set fem_", 17) == 0 &&
      (the_mesh.hasPendingWork() || radio_driver.isReceiving() || !radio_driver.isInRecvMode())) {
    snprintf(reply, capacity, "ERR settings busy");
    return true;
  }
  return device_settings.handle(command, reply, capacity, allow_mutation);
}

static smartui::RadioSettingsState readRadioSettings() {
  const NodePrefs& p = *the_mesh.getNodePrefs();
  smartui::RadioSettingsState s;
  s.frequency_mhz = p.freq;
  s.bandwidth_khz = p.bw;
  s.sf = p.sf;
  s.cr = p.cr;
  s.path_bytes = p.path_hash_mode + 1;
  s.tx_dbm = p.tx_power_dbm;
  s.repeat = p.isRepeatEn();
  s.advert_minutes = p.auto_advert_interval_mins;
  return s;
}

static void writeRadioSettings(const smartui::RadioSettingsState& s) {
  NodePrefs& p = *the_mesh.getNodePrefs();
  p.freq = s.frequency_mhz;
  p.bw = s.bandwidth_khz;
  p.sf = s.sf;
  p.cr = s.cr;
  p.path_hash_mode = s.path_bytes - 1;
  p.auto_advert_interval_mins = s.advert_minutes;
  // No assignments to TX power, repeat, identity or UI preferences.
}

static bool validateRadioSettings(const smartui::RadioSettingsState& s) {
  return the_mesh.validateLocalRadioSettings(s.frequency_mhz, s.bandwidth_khz, s.sf, s.cr);
}
static bool applyRadioSettings(const smartui::RadioSettingsState& s) {
  return the_mesh.applyLocalRadioSettings(s.frequency_mhz, s.bandwidth_khz, s.sf, s.cr);
}
static bool repeatFrequencyAllowed(uint32_t khz) { return the_mesh.localRepeatFrequencyAllowed(khz); }
static void applyAdvertSettings() { the_mesh.applyLocalAdvertInterval(); }
static bool radioSettingsBusy() {
  return connection_controller.deviceApiBusy() || the_mesh.localRadioSettingsBusy();
}
static bool radioSettingsHealthy() { return the_mesh.localRadioSettingsHealthy(); }

static const char* apiMelodyName(uint8_t id) {
#ifdef DISPLAY_CLASS
  return ui_task.getNotifyToneName(id);
#else
  (void)id;
  return nullptr;
#endif
}

static smartui::ToneBridgeResult apiSetToneBridge(bool enabled) {
#ifdef DISPLAY_CLASS
  return ui_task.setNotifyToneBridgeEnabled(enabled);
#else
  (void)enabled;
  return smartui::ToneBridgeResult::UNSUPPORTED;
#endif
}

// Upstream MeshCore command names on CMD66. Each setter is the one the binary
// companion command with the same effect uses.
static smartui::MeshCoreCliResult cliResult(bool ok) {
  return ok ? smartui::MeshCoreCliResult::OK : smartui::MeshCoreCliResult::STORAGE;
}
static smartui::MeshCoreCliState readMeshCoreCliState() {
  const NodePrefs& p = *the_mesh.getNodePrefs();
  smartui::MeshCoreCliState s;
  s.freq = p.freq;
  s.bw = p.bw;
  s.sf = p.sf;
  s.cr = p.cr;
  s.tx_dbm = p.tx_power_dbm;
  s.max_tx_dbm = MAX_LORA_TX_POWER;
  s.airtime_factor = p.airtime_factor;
  s.rx_delay = p.rx_delay_base;
  s.multi_acks = p.multi_acks;
  s.path_hash_mode = p.path_hash_mode;
  s.rx_gain = p.rx_boosted_gain != 0;
  s.tz_minutes = p.timezone_offset_minutes;
  return s;
}
static smartui::MeshCoreCliResult cliSetName(const char* name) {
  return cliResult(the_mesh.setLocalNodeName(name));
}
static smartui::MeshCoreCliResult cliSetPin(uint32_t pin) {
  return cliResult(the_mesh.setLocalBlePin(pin));
}
static smartui::MeshCoreCliResult cliSetTxPower(int8_t dbm) {
  if (the_mesh.localRadioSettingsBusy()) return smartui::MeshCoreCliResult::BUSY;
  return cliResult(the_mesh.setLocalTxPower(dbm));
}
static smartui::MeshCoreCliResult cliSetTuning(float rx_delay, float airtime_factor) {
  return cliResult(the_mesh.setLocalTuning(rx_delay, airtime_factor));
}
static smartui::MeshCoreCliResult cliSetMultiAcks(uint8_t count) {
  return cliResult(the_mesh.setLocalMultiAcks(count));
}
static smartui::MeshCoreCliResult cliSetPathHashMode(uint8_t mode) {
  return cliResult(the_mesh.setLocalPathHashMode(mode));
}
static smartui::MeshCoreCliResult cliSetRxGain(bool boosted) {
  // The same gate as FEM: never retune the receiver under TX, RX or queued work.
  if (the_mesh.localRadioSettingsBusy()) return smartui::MeshCoreCliResult::BUSY;
  bool supported = true;
  const bool saved = the_mesh.setLocalRxBoostedGain(boosted, supported);
  if (!supported) return smartui::MeshCoreCliResult::UNSUPPORTED;
  return cliResult(saved);
}
static smartui::MeshCoreCliResult cliSetTimezoneMinutes(int16_t minutes) {
  return cliResult(the_mesh.setLocalTimezoneMinutes(minutes));
}
static bool cliRadioCommand(const char* command, char* reply, size_t capacity, bool allowed) {
  return radio_settings.handle(command, reply, capacity, allowed);
}
static smartui::MeshCoreCliResult cliReboot() {
  // Emergency CLI reset: do not enter flash I/O or wait for radio work.
  // Pending RAM-only changes may be lost. Transport access is checked upstream.
  board.reboot();
  return smartui::MeshCoreCliResult::UNSUPPORTED;  // A real reset does not return.
}
static smartui::MeshCoreCliResult cliPowerOff() {
  if (!the_mesh.flushPendingStorage()) return smartui::MeshCoreCliResult::STORAGE;
#ifdef DISPLAY_CLASS
  ui_task.shutdown();
#else
  board.powerOff();
#endif
  return smartui::MeshCoreCliResult::UNSUPPORTED;  // This board stayed on.
}
static bool cliWifiStatus(bool& associated, char* ip, size_t capacity) {
  const CompanionStatus current = connection_controller.status();
  if (!(current.capabilities & COMPANION_CAP_WIFI)) return false;
  associated = current.wifiAssociated;
  snprintf(ip, capacity, "%s", current.wifiLocalIp);
  return true;
}
static bool cliBusy() { return connection_controller.deviceApiBusy(); }

static bool readRemoteCliPermission(const uint8_t key[32], bool& enabled) {
  const ContactInfo* contact = the_mesh.lookupContactByPubKey(key, PUB_KEY_SIZE);
  if (!contact) return false;
  enabled = contact->isRemoteCLIAllowed();
  return true;
}
static bool writeRemoteCliPermission(const uint8_t key[32], bool enabled) {
  return the_mesh.setRemoteCliPermission(key, enabled);
}
static bool handleCompanionRemoteCliPermission(const char* command, char* reply,
                                               size_t capacity, bool allow_mutation) {
  return smartui::handleRemoteCliPermissionCommand(command, reply, capacity,
      allow_mutation && connection_controller.deviceApiWritesAllowed(),
      connection_controller.deviceApiBusy(), readRemoteCliPermission, writeRemoteCliPermission);
}

bool executeMeshCoreCliCommand(const char* command, char* reply, size_t capacity) {
  if (handleCompanionRemoteCliPermission(command, reply, capacity,
      connection_controller.deviceApiWritesAllowed())) return true;
  // Human-facing aliases reuse the exact local UI transactions and their
  // storage, transport, ADC and FEM busy gates. RemoteCli checks permission and
  // rejects commands that own a local session before entering this dispatcher.
  if (smartui::handleSmartUiConsoleCommand(command, reply, capacity,
                                          executeSmartUiCliCommand)) return true;
  return meshcore_cli.handle(command, reply, capacity,
                             connection_controller.deviceApiWritesAllowed());
}

// Standard CMD66 carries short SmartUI commands. The archived 0.11 C9
// protocol, inbox ownership and event pushes are not enabled in this release.
bool executeSmartUiCliCommand(const char* command, char* reply, size_t capacity) {
  const bool writable = connection_controller.deviceApiWritesAllowed();
  if (smartui::handleCoreSettingsCommand(command, reply, capacity, writable,
      meshcore_cli, the_mesh.getNodePrefs()->node_name, MAX_LORA_TX_POWER)) return true;
  if (strcmp(command, "ui hello") == 0) {
    snprintf(reply, capacity,
        "OK ui hello version=1 firmware=%s max_command=156 max_reply=156 write=%u sync=0 events=0 meshcore=1 console=1 control=1 ble_pin=%u",
        SMARTUI_VERSION, writable ? 1U : 0U,
#ifdef BLE_PIN_CODE
        1U
#else
        0U
#endif
        );
    return true;
  }
  if (connection_controller.handleCliCommand(command, reply, capacity, writable)) return true;
  if (radio_settings.handle(command, reply, capacity, writable)) return true;
  const bool read = strncmp(command, "ui caps ", 8) == 0 ||
                    strncmp(command, "ui schema ", 10) == 0 ||
                    strncmp(command, "ui get ", 7) == 0 ||
                    strncmp(command, "ui melody ", 10) == 0 ||
                    strcmp(command, "ui adc service") == 0 ||
                    strcmp(command, "ui adc manual") == 0 ||
                    strcmp(command, "ui adc service stop") == 0;
  if (!read && connection_controller.deviceApiBusy()) {
    snprintf(reply, capacity, "ERR ui busy");
    return true;
  }
  if (!read && !writable) {
    snprintf(reply, capacity, "ERR ui readonly");
    return true;
  }
  // FEM changes must never interrupt TX, RX, queued radio work or maintenance.
  if (strncmp(command, "ui set fem_", 11) == 0 &&
      (the_mesh.hasPendingWork() || radio_driver.isReceiving() || !radio_driver.isInRecvMode())) {
    snprintf(reply, capacity, "ERR ui busy");
    return true;
  }
  return smartui::handleSmartUiSettingsCli(cli_device_settings, command, reply, capacity, writable);
}

void resetSmartUiCliSession() {
  if (adc_calibration_service.owner() == smartui::AdcCalibrationService::Owner::USB_COMPANION)
    stopSmartUiAdcCalibrationService();
  cli_device_settings.resetSession();
  connection_controller.resetApiSession();
}

static void resetCompanionSession() {
  the_mesh.resetLocalAppSession();
}

static void setWifiSleepInhibit(bool inhibit) {
#if defined(ESP32)
  board.setInhibitSleep(inhibit);
  companion_wifi_awake = inhibit;
  // This firmware uses automatic IDF sleep, not ESP32Board::sleep().
  // Acquire before WiFi setup can yield; release is reconciled in loop().
  if (inhibit && companion_sleep_lock && !companion_sleep_lock_held) {
    companion_sleep_lock_held = esp_pm_lock_acquire(companion_sleep_lock) == ESP_OK;
  }
#else
  (void)inhibit;
#endif
}

static bool isCompanionCliRescue() {
  return the_mesh.isCLIRescue();
}

static const char* companionBoardName() {
  return board.getManufacturerName();
}

static const char* companionQuickReply(uint8_t slot) {
  return the_mesh.getQuickReplyOverride(slot);
}

static bool setCompanionQuickReply(uint8_t slot, const char* text) {
  return the_mesh.setQuickReplyOverride(slot, text);
}

static bool isCompanionStorageQuarantined() {
  return the_mesh.isStorageRecoveryRequired();
}

#if defined(ENABLE_USB_INTERFACE) && \
    (defined(NRF52_PLATFORM) || \
     (defined(ESP32) && defined(ARDUINO_USB_CDC_ON_BOOT) && \
      ARDUINO_USB_CDC_ON_BOOT))
static bool isUsbCompanionLinkPresent(void*) {
#if defined(NRF52_PLATFORM)
  return Serial.dtr();
#else
  return static_cast<bool>(Serial);
#endif
}
#endif
#endif

/* END GLOBAL OBJECTS */

static bool radio_initialized = false;

#include <helpers/ui/companion-new/RecoveryBatteryGuard.h>

static void serviceFatalBatterySafety() {
#if defined(AUTO_SHUTDOWN_MILLIVOLTS) && AUTO_SHUTDOWN_MILLIVOLTS > 0
  static smartui::RecoveryBatteryGuard guard;
  const uint32_t now = millis();
  if (guard.sampleDue(now) && guard.update(now, board.getBattMilliVolts(),
      board.isExternalPowered(), AUTO_SHUTDOWN_MILLIVOLTS)) {
    // No preferences or usable filesystem are assumed here. Never attempt a
    // lazy write/format while the battery is already below the safe threshold.
    board.powerOff();
  }
#endif
#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.loop();
#endif
}

#if defined(ESP32) && defined(DISPLAY_CLASS) && (UI_V3_STORAGE_RECOVERY || UI_SAFE_STORAGE_RECOVERY)
  #include <helpers/ui/companion-new/V3StorageRecovery.h>
#endif

void halt() {
  if (radio_initialized) radio_driver.powerOff();
  const uint32_t started = millis();
  bool display_off = false;
  for (;;) {
    serviceFatalBatterySafety();
#ifdef DISPLAY_CLASS
    if (!display_off && static_cast<uint32_t>(millis() - started) >= 30000) {
      display.turnOff();
      display_off = true;
    }
#endif
    delay(20); // yield to RTOS/watchdog instead of spinning at full CPU load
  }
}

#ifdef DISPLAY_CLASS
static void showFatalStorageError(DisplayDriver* disp, const char* title,
                                  const char* action) {
  if (!disp) return;
  disp->startFrame();
  disp->setTextSize(1);
  disp->setColor(UIColor::warning_txt);
  const int first_line = max(0, disp->height() / 2 - 10);
  disp->drawTextCentered(disp->width() / 2, first_line, title);
  disp->drawTextCentered(disp->width() / 2, first_line + 14, action);
  disp->endFrame();
}
#endif

/* WIFI RECONNECT TRACKERS */
#if (defined(ENABLE_WIFI_INTERFACE) || defined(WIFI_SSID)) && \
    !(defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR)
  bool wifi_needs_reconnect = false;
  unsigned long last_wifi_reconnect_attempt = 0;
  char wifi_ssid[33] = WIFI_SSID;
  char wifi_pwd[64] = WIFI_PWD;
  bool wifi_was_connected = false;
  bool wifi_enabled = false;
#endif

#if defined(DISPLAY_CLASS) && defined(EINK_REFRESH_LOOP)
static void loopDuringDisplayRefresh();
#endif

void setup() {
  // Keep an exact-source marker in the linked image for release validation.
  // The volatile reads prevent link-time removal of this non-display metadata.
  const volatile char* build_identity = "SmartUI-source:" SMARTUI_BUILD_SHA;
  for (size_t i = 0; i < sizeof("SmartUI-source:" SMARTUI_BUILD_SHA); ++i)
    (void)build_identity[i];
#ifdef MESHCORE_UI_VERSION
  // Headless builds never render a splash, so retain the board/profile marker
  // here as well. Every byte must survive LTO and linker garbage collection.
  const volatile char* release_metadata = MESHCORE_UI_VERSION;
  for (size_t i = 0; i < sizeof(MESHCORE_UI_VERSION); ++i)
    (void)release_metadata[i];
#endif
  Serial.begin(115200);
  board.begin();

#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.begin();
#endif

#ifdef DISPLAY_CLASS
  DisplayDriver* disp = NULL;
#if !SMARTUI_HEADLESS
  if (display.begin()) {
    disp = &display;
    disp->startFrame();
  #ifdef ST7789
    disp->setTextSize(2);
  #endif
    disp->drawTextCentered(disp->width() / 2, 28, "Loading...");
    disp->endFrame();
  }
#endif
#endif

  if (!radio_init()) { halt(); }
  radio_initialized = true;

  fast_rng.begin(radio_driver.getRngSeed());

  bool storage_ready = true;
  bool mesh_started = false;
#if defined(NRF52_PLATFORM) || defined(STM32_PLATFORM)
  #if defined(NRF52_PLATFORM)
  // Initialize virgin flash, but never auto-format a damaged existing store.
  storage_ready = shared_flash_cache_lock.begin() && smartui::mountAtStartupOrInitializeErased(
      InternalFS, internal_storage_region.config());
  #else
  storage_ready = InternalFS.begin();
  #endif
  if (storage_ready) {
  #if defined(QSPIFLASH)
    storage_ready = QSPIFlash.begin();
    if (!storage_ready) {
      // debug output might not be available at this point, might be too early. maybe should fall back to InternalFS here?
      MESH_DEBUG_PRINTLN("CustomLFS_QSPIFlash: failed to initialize");
    } else {
      MESH_DEBUG_PRINTLN("CustomLFS_QSPIFlash: initialized successfully");
    }
  #else
  #if defined(EXTRAFS)
    #if defined(NRF52_PLATFORM)
      storage_ready = smartui::mountAtStartupOrInitializeErased(
          ExtraFS, extra_storage_region.config());
    #else
      // Call the non-formatting base mount directly. CustomLFS::begin() erases
      // and formats this region after any mount failure, which can turn a
      // transient error into loss of contacts/channels.
      storage_ready = ExtraFS.Adafruit_LittleFS::begin();
    #endif
      if (!storage_ready) {
        MESH_DEBUG_PRINTLN("CustomLFS: mount failed; refusing to auto-format persistent data");
      }
  #endif
  #endif
  if (storage_ready) {
    store.begin();
    mesh_started = the_mesh.begin(
    #ifdef DISPLAY_CLASS
        disp != NULL
    #else
        false
    #endif
    );
  }
  }
#elif defined(RP2040_PLATFORM)
  storage_ready = LittleFS.begin();
  if (storage_ready) {
    store.begin();
    mesh_started = the_mesh.begin(
    #ifdef DISPLAY_CLASS
        disp != NULL
    #else
        false
    #endif
    );
  }
#elif defined(ESP32)
  // Never turn a transient mount failure into an implicit factory reset.
  // Release boards may initialize only a hash-verified factory-empty image;
  // other data requires explicit recovery confirmation, never a mount-failure wipe.
#if (UI_V3_STORAGE_RECOVERY || UI_SAFE_STORAGE_RECOVERY) && defined(DISPLAY_CLASS)
  storage_ready = smartui::v3MountStorage(disp);
#else
  storage_ready = SPIFFS.begin(false);
#endif
  if (!storage_ready) {
    MESH_DEBUG_PRINTLN("SPIFFS mount failed; refusing to auto-format persistent data");
  } else {
    store.begin();
    mesh_started = the_mesh.begin(
      #ifdef DISPLAY_CLASS
          disp != NULL
      #else
          false
      #endif
    );
  }
#else
  #error "need to define filesystem"
#endif

  if (!storage_ready) {
    MESH_DEBUG_PRINTLN("STORAGE ERROR: persistent filesystem is unavailable; refusing to continue");
#ifdef DISPLAY_CLASS
    showFatalStorageError(disp, "STORAGE ERROR", "RESTART / REFLASH");
#endif
    halt();
  }

  if (!mesh_started) {
    // A failed radio profile is not identity corruption. Never offer a
    // destructive identity reset as the remedy for an SPI/configuration error.
    if (the_mesh.isRadioStartupError()) {
      MESH_DEBUG_PRINTLN("RADIO ERROR: cannot apply a supported radio profile");
#ifdef DISPLAY_CLASS
      showFatalStorageError(disp, "RADIO ERROR", "CHECK MODULE");
#endif
      halt();
    }
    MESH_DEBUG_PRINTLN("IDENTITY ERROR: restore a valid identity backup or perform an explicit factory reset");
#ifdef DISPLAY_CLASS
    showFatalStorageError(disp, "IDENTITY ERROR", "RESTORE / RESET");
#endif
#if defined(ESP32) && defined(DISPLAY_CLASS) && (UI_V3_STORAGE_RECOVERY || UI_SAFE_STORAGE_RECOVERY)
    smartui::v3StorageRecoveryMenu(disp, true);
#endif
    halt();
  }

// add bluetooth interface
#if defined(BLE_PIN_CODE)
  char *prefix = BLE_NAME_PREFIX;
  char *ble_name = the_mesh.getNodePrefs()->node_name;
  if (the_mesh.getNodePrefs()->ble_name[0]) {
    prefix = "";
    ble_name = the_mesh.getNodePrefs()->ble_name;
  }
  bluetooth_interface.begin((const char *) prefix, ble_name, the_mesh.getBLEPin());
  interface_manager.addInterface(InterfaceType::Bluetooth, &bluetooth_interface);
#endif

// add wifi interface
#if defined(ESP32) && defined(SMARTUI_CONNECTION_SELECTOR) && \
    SMARTUI_CONNECTION_SELECTOR
  // Credentials and association are owned by ConnectionController.  Starting
  // the transport here only records its TCP port; exclusive selection decides
  // when the listener becomes available.
  wifi_interface.begin(TCP_PORT);
  interface_manager.addInterface(InterfaceType::WiFi, &wifi_interface);
#elif defined(ENABLE_WIFI_INTERFACE) || defined(WIFI_SSID)
  // Upstream WiFi preferences apply only to non-SmartUI transports. SmartUI
  // keeps its confirmed, exclusive connection selection in ConnectionController.
  #ifdef ENABLE_WIFI_INTERFACE
  if (the_mesh.getNodePrefs()->wifi_ssid[0]) {
    StrHelper::strncpy(wifi_ssid, the_mesh.getNodePrefs()->wifi_ssid, sizeof(wifi_ssid));
    StrHelper::strncpy(wifi_pwd, the_mesh.getNodePrefs()->wifi_pwd, sizeof(wifi_pwd));
  }
  wifi_enabled = the_mesh.getNodePrefs()->wifi_enabled;
  #else
  wifi_enabled = true;
  #endif
  if (wifi_enabled && wifi_ssid[0]) {
  #if defined(ESP32)
  board.setInhibitSleep(true);   // prevent sleep when WiFi is active
  WiFi.setAutoReconnect(true);

  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info){
      if (event == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) {
          WIFI_DEBUG_PRINTLN("WiFi disconnected. Flagging for reconnect...");
          wifi_needs_reconnect = true;
      } else if (event == ARDUINO_EVENT_WIFI_STA_GOT_IP) {
          WIFI_DEBUG_PRINTLN("WiFi connected successfully!");
          wifi_needs_reconnect = false;
      }
  });
  #endif
  #if defined(RP2040_PLATFORM)
  WiFi.beginNoBlock(wifi_ssid, wifi_pwd);
  last_wifi_reconnect_attempt = millis();
  #else
  WiFi.begin(wifi_ssid, wifi_pwd);
  #endif
  wifi_interface.begin(TCP_PORT);
  interface_manager.addInterface(InterfaceType::WiFi, &wifi_interface);
  }
#endif

// add usb interface
#if defined(ENABLE_USB_INTERFACE)
  #if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR && \
      (defined(NRF52_PLATFORM) || \
       (defined(ESP32) && defined(ARDUINO_USB_CDC_ON_BOOT) && \
        ARDUINO_USB_CDC_ON_BOOT))
  usb_serial_interface.begin(Serial, isUsbCompanionLinkPresent);
  #else
  usb_serial_interface.begin(Serial);
  #endif
  interface_manager.addInterface(InterfaceType::USB, &usb_serial_interface);
#endif

// add ethernet interface
#if defined(ETHERNET_ENABLED)
  ethernet_interface.begin();
  interface_manager.addInterface(InterfaceType::Ethernet, &ethernet_interface);
#endif

#ifdef HAS_ESP_MDNS
  const char* nodeName = the_mesh.getNodeName();

  // "meshcore_" prefix + sanitized node name, capped at 63 chars (max DNS label length)
  char mdnsName[64];
  const size_t prefixLen = snprintf(mdnsName, sizeof(mdnsName), "meshcore_");
  size_t pos = prefixLen;
  for (size_t i = 0; nodeName[i] != '\0' && pos < sizeof(mdnsName) - 1; ++i) {
    const char c = nodeName[i];
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
        (c >= '0' && c <= '9') || c == '-' || c == '_') {
      mdnsName[pos++] = c;
    }
  }
  mdnsName[pos] = '\0';

  if (!MDNS.begin(mdnsName)) {
    WIFI_DEBUG_PRINTLN("mDNS failed to start!");
  } else {
    MDNS.addService("meshcore", "tcp", TCP_PORT);
    MDNS.addServiceTxt("meshcore", "tcp", "node-name", nodeName);
    MDNS.addServiceTxt("meshcore", "tcp", "firmware-version", FIRMWARE_VERSION);
    char protocol[12];
    snprintf(protocol, sizeof(protocol), "%d", (int)FIRMWARE_VER_CODE);
    MDNS.addServiceTxt("meshcore", "tcp", "protocol-version", (const char*)protocol);
    MDNS.addServiceTxt("meshcore", "tcp", "build-date", __DATE__);
    MDNS.addServiceTxt("meshcore", "tcp", "build-time", __TIME__);
  }
#endif

// add hardware serial interface
#if defined(SERIAL_RX)
  companion_serial.setPins(SERIAL_RX, SERIAL_TX);
  companion_serial.begin(115200);
  hardware_serial_interface.begin(companion_serial);
  interface_manager.addInterface(InterfaceType::HardwareSerial, &hardware_serial_interface);
#endif

  the_mesh.startInterface(interface_manager);
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  ConnectionControllerHooks connection_hooks;
  connection_hooks.resetLocalSession = resetCompanionSession;
  connection_hooks.setWifiSleepInhibit = setWifiSleepInhibit;
  connection_hooks.isCliRescue = isCompanionCliRescue;
  connection_hooks.isStorageQuarantined = isCompanionStorageQuarantined;
  connection_hooks.getBoardName = companionBoardName;
#ifdef BLE_PIN_CODE
  connection_hooks.getBLEPin = []() -> uint32_t { return the_mesh.getBLEPin(); };
#endif
  connection_hooks.getQuickReply = companionQuickReply;
  connection_hooks.setQuickReply = setCompanionQuickReply;
  connection_hooks.handleDeviceSettings = handleCompanionDeviceSettings;
  connection_hooks.reboot = []() { board.reboot(); };
  connection_hooks.handleRemoteCliPermission = handleCompanionRemoteCliPermission;
  connection_controller.begin(
      store, interface_manager, Serial,
    #if defined(ESP32)
      &wifi_interface,
    #else
      nullptr,
    #endif
      connection_hooks);
#endif

#if ENV_INCLUDE_GPS == 1
  // Apply PowerSaving profile for GPS
  if (sensors.getLocationProvider() != NULL) {
    // GPS on and off duration in seconds
    sensors.getLocationProvider()->setPowerSavingProfile(the_mesh.getNodePrefs()->powersaving_enabled, 600,
                                                         1800); // Max 10 minutes, 30 minutes
  }
#endif

  sensors.begin();

#if ENV_INCLUDE_GPS == 1
  the_mesh.applyGpsPrefs();
#endif

#ifdef DISPLAY_CLASS
  ui_task.begin(disp, &sensors, the_mesh.getNodePrefs(), &interface_manager, &the_mesh, the_mesh.getBLEPin(), FIRMWARE_VERSION, FIRMWARE_BUILD_DATE);
  // Stock UIs consume MeshEventListener callbacks; SmartUI uses the explicit
  // AbstractUITask hooks MyMesh already calls (its listener hooks are no-ops).
  the_mesh.setListener(&ui_task);
  #ifdef EINK_REFRESH_LOOP
    if (disp != NULL) disp->setBusyHook(loopDuringDisplayRefresh);
  #endif
  #if defined(HELTEC_WIRELESS_PAPER)
    paper_display_attached = (disp != nullptr);
  #endif
#endif

#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  smartui::DeviceSettingsHooks settings_hooks;
  settings_hooks.read = readDeviceSettings;
  settings_hooks.write = writeDeviceSettings;
  settings_hooks.save = saveDeviceSettings;
  settings_hooks.apply = applyDeviceSettings;
  settings_hooks.caps = deviceSettingsCapabilities;
  settings_hooks.batteryMilliVolts = deviceBatteryMilliVolts;
  settings_hooks.batteryCalibrationSample = deviceBatteryCalibrationSample;
  settings_hooks.adcMultiplier = deviceAdcMultiplier;
  settings_hooks.millis = deviceSettingsMillis;
  settings_hooks.pinAllowed = deviceSettingsPinAllowed;
  settings_hooks.pinOptions = deviceSettingsPinOptions;
  settings_hooks.pinValue = deviceSettingsPinValue;
  settings_hooks.testNotification = testDeviceNotification;
  settings_hooks.previewSound = previewDeviceSound;
  settings_hooks.melodyName = apiMelodyName;
  settings_hooks.setToneBridge = apiSetToneBridge;
  settings_hooks.setNightQuiet = setDeviceNightQuiet;
  settings_hooks.adcService = consoleAdcService;
  settings_hooks.adcCommitted = stopSmartUiAdcCalibrationService;
  device_settings.begin(settings_hooks);
  settings_hooks.adcService = companionAdcService;
  cli_device_settings.begin(settings_hooks);
  smartui::RadioSettingsHooks radio_hooks;
  radio_hooks.read = readRadioSettings;
  radio_hooks.write = writeRadioSettings;
  radio_hooks.save = saveDeviceSettings;
  radio_hooks.validate = validateRadioSettings;
  radio_hooks.repeatAllowed = repeatFrequencyAllowed;
  radio_hooks.applyRadio = applyRadioSettings;
  radio_hooks.applyAdvert = applyAdvertSettings;
  radio_hooks.busy = radioSettingsBusy;
  radio_hooks.healthy = radioSettingsHealthy;
  radio_settings.begin(radio_hooks);
  smartui::MeshCoreCliHooks meshcore_hooks;
  meshcore_hooks.read = readMeshCoreCliState;
  meshcore_hooks.setName = cliSetName;
  meshcore_hooks.setPin = cliSetPin;
  meshcore_hooks.setTxPower = cliSetTxPower;
  meshcore_hooks.setTuning = cliSetTuning;
  meshcore_hooks.setMultiAcks = cliSetMultiAcks;
  meshcore_hooks.setPathHashMode = cliSetPathHashMode;
  meshcore_hooks.setRxGain = cliSetRxGain;
  meshcore_hooks.setTimezoneMinutes = cliSetTimezoneMinutes;
  meshcore_hooks.radioCommand = cliRadioCommand;
  meshcore_hooks.reboot = cliReboot;
  meshcore_hooks.powerOff = cliPowerOff;
  meshcore_hooks.wifiStatus = cliWifiStatus;
  meshcore_hooks.busy = cliBusy;
  meshcore_cli.begin(meshcore_hooks);
#endif

  board.onBootComplete();

#if defined(ESP32_PLATFORM)
  #if defined(BLE_PIN_CODE) && !CONFIG_IDF_TARGET_ESP32C6
    // Enable BLE sleep
    esp_bt_sleep_enable();
  #endif

#if CONFIG_IDF_TARGET_ESP32C3
  esp_pm_config_esp32c3_t pm_config;
#elif CONFIG_IDF_TARGET_ESP32S3
  esp_pm_config_esp32s3_t pm_config;
#elif CONFIG_IDF_TARGET_ESP32
  esp_pm_config_esp32_t pm_config;
#elif CONFIG_IDF_TARGET_ESP32C6
  esp_pm_config_t pm_config;
#endif

  // Configure Power Management
#if ESP32_HW_USB_CDC && defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  // PowerSaving variant (PS18 e3fd3b53): HW USB CDC (Heltec V4, XIAO S3...) may
  // auto light sleep; loop() holds companion_sleep_lock while a PC is connected,
  // because light sleep stops the USB Serial/JTAG peripheral.
  pm_config = { .max_freq_mhz = 80, .min_freq_mhz = 40, .light_sleep_enable = true };
#elif (defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT) || \
    (defined(ENABLE_USB_INTERFACE) && \
     !(defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR))
  // Disable automatic light sleep for USB CDC Serial and USB Companion
  pm_config = { .max_freq_mhz = 80, .min_freq_mhz = 40, .light_sleep_enable = false };
#else
  pm_config = { .max_freq_mhz = 80, .min_freq_mhz = 40, .light_sleep_enable = true };
#endif

#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  if (pm_config.light_sleep_enable) {
    const esp_err_t lock_result = esp_pm_lock_create(
        ESP_PM_NO_LIGHT_SLEEP, 0, "smartui_io", &companion_sleep_lock);
    if (lock_result != ESP_OK ||
        esp_pm_lock_acquire(companion_sleep_lock) != ESP_OK) {
      // Prefer stable USB over sleeping without a working transport guard.
      pm_config.light_sleep_enable = false;
    } else {
      companion_sleep_lock_held = true;
    }
  }
#endif
  esp_err_t errPM = esp_pm_configure(&pm_config);
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  // Selected USB carries framed companion traffic only.  Never inject text
  // diagnostics into that byte stream.
  if (connection_controller.status().usbConsoleEnabled) {
#endif
  if (errPM == ESP_OK) {
    Serial.println("Power Management configured successfully");
  } else {
    Serial.printf("Power Management failed to configure: %d\r\n", errPM);
  }
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  }
#endif
#endif
}

// Work that must keep running even while the UI is blocked (e.g. by an e-ink refresh).
// Called from loop() and from the display busy hook, so both always run the same set.
static void loopCore() {
  the_mesh.loop();
  interface_manager.loop();
  sensors.loop();
}

#if defined(DISPLAY_CLASS) && defined(EINK_REFRESH_LOOP)
// Runs from inside the e-ink busy wait, so radio/BLE/sensors keep going during a panel refresh.
// Must not touch the display: UI listener callbacks only update state and schedule the next frame.
static void loopDuringDisplayRefresh() {
  static bool active = false;
  if (active) return;
  active = true;
  loopCore();
  active = false;
}
#endif

void loop() {
#if defined(HELTEC_WIRELESS_PAPER) && defined(DISPLAY_CLASS) && !SMARTUI_HEADLESS
  // A bounded boot-time display failure must not make the node permanently
  // headless. E213 owns the exponential backoff and bounds each retry.
  // Retry only twice after the initial attempt. A physically absent display
  // must not consume SPI time and power forever on a functioning headless node.
  static uint8_t paper_attach_attempts = 0;
  if (!paper_display_attached && paper_attach_attempts < 2 &&
      !ui_task.shouldDeferPaperDisplay() && display.retryAfterMillis() == 0) {
    ++paper_attach_attempts;
    if (display.begin()) paper_display_attached = ui_task.attachDisplay(&display);
  }
#endif
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  connection_controller.loop();
#endif
  loopCore();
#if defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  serviceAdcCalibrationWindow();
#endif
#ifdef DISPLAY_CLASS
  ui_task.loop();
#endif
  rtc_clock.tick();
  board.loop();
#ifdef HAS_EXTERNAL_WATCHDOG
  external_watchdog.loop();
#endif

#if defined(ESP32_PLATFORM) && defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR
  if (companion_sleep_lock) {
    bool ui_active = false;
#ifdef DISPLAY_CLASS
    ui_active = ui_task.shouldHoldLightSleepLock();
#endif
    // PowerSaving variant (PS18 e3fd3b53): no auto light sleep while a PC is
    // connected over HW USB CDC, so the USB console/companion link survives.
    const bool usb_host = PowerSaving::isUsbHostConnected();
    const bool hold = smartui::holdCompanionLightSleep(
        connection_controller.status().selected == CompanionMode::USB || usb_host,
        companion_wifi_awake, connection_controller.consoleActive(millis()),
        ui_active, the_mesh.isCLIRescue());
    if (hold && !companion_sleep_lock_held) {
      companion_sleep_lock_held = esp_pm_lock_acquire(companion_sleep_lock) == ESP_OK;
    } else if (!hold && companion_sleep_lock_held) {
      if (esp_pm_lock_release(companion_sleep_lock) == ESP_OK)
        companion_sleep_lock_held = false;
    }
  }
#endif

  if (!the_mesh.hasPendingWork()) {
#if defined(NRF52_PLATFORM)
    board.sleep(0); // nrf ignores seconds param, sleeps whenever possible
#elif defined(ESP32_PLATFORM)
  #if defined(BLE_PIN_CODE)
    if (!bluetooth_interface.isReadBusy() && !bluetooth_interface.isWriteBusy()) { // BLE is not busy
      vTaskDelay(pdMS_TO_TICKS(10)); // attempt to sleep
    }
  #elif defined(ENABLE_USB_INTERFACE)
    // PowerSaving variant (PS18 44b26fb1, fff1adbc): a USB companion yields only
    // when USB is idle and no PC needs it (UART/TinyUSB CDC: never).
    if (!PowerSaving::hasUsbPendingWork() &&
        !usb_serial_interface.isReadBusy() && !usb_serial_interface.isWriteBusy()) {
      vTaskDelay(pdMS_TO_TICKS(10)); // attempt to sleep
    }
  #endif
#endif
  }

#if (defined(ENABLE_WIFI_INTERFACE) || defined(WIFI_SSID)) && \
    !(defined(SMARTUI_CONNECTION_SELECTOR) && SMARTUI_CONNECTION_SELECTOR)
  if (wifi_enabled && wifi_ssid[0]) {
  #if defined(RP2040_PLATFORM)
  wifi_needs_reconnect = WiFi.status() != WL_CONNECTED;
  wifi_was_connected = !wifi_needs_reconnect;
  #endif
  if (wifi_needs_reconnect && (millis() - last_wifi_reconnect_attempt > WIFI_RETRY_INTERVAL)) {
    WIFI_DEBUG_PRINTLN("Attempting manual WiFi reconnect...");
    #if defined(RP2040_PLATFORM)
    WiFi.setTimeout(WIFI_RETRY_TIMEOUT);
    WiFi.beginNoBlock(wifi_ssid, wifi_pwd);
    #else
    WiFi.disconnect();
    WiFi.reconnect();
    #endif
    last_wifi_reconnect_attempt = millis();
  }
  }
#endif
}
