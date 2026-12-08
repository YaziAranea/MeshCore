#pragma once

#include <MeshCore.h>
#include "RTCClockQuality.h"
#include "BoardLedControl.h"
#include <Arduino.h>

#ifndef USER_BTN_PRESSED
#define USER_BTN_PRESSED LOW
#endif

#if defined(ESP_PLATFORM)

#include <rom/rtc.h>
#include <sys/time.h>
#include <Wire.h>
#include "soc/rtc.h"
#include "esp_system.h"
#include <driver/rtc_io.h>
#include <helpers/KeyValueStore.h>

class ESP32Board : public mesh::MainBoard {
protected:
  uint8_t startup_reason;
  bool inhibit_sleep = false;
  uint32_t inhibit_sleep_until = 0;
  static inline portMUX_TYPE sleepMux = portMUX_INITIALIZER_UNLOCKED;

public:
  void begin() {
    // for future use, sub-classes SHOULD call this from their begin()
    startup_reason = BD_STARTUP_NORMAL;

  #ifdef ESP32_CPU_FREQ
    setCpuFrequencyMhz(ESP32_CPU_FREQ);
  #endif

  #ifdef PIN_VBAT_READ
    // battery read support
    pinMode(PIN_VBAT_READ, INPUT);
    adcAttachPin(PIN_VBAT_READ);
  #endif

  #ifdef P_LORA_TX_LED
    pinMode(P_LORA_TX_LED, OUTPUT);
    digitalWrite(P_LORA_TX_LED, LOW);
  #endif

  #if defined(PIN_BOARD_SDA) && defined(PIN_BOARD_SCL)
   #if PIN_BOARD_SDA >= 0 && PIN_BOARD_SCL >= 0
    Wire.begin(PIN_BOARD_SDA, PIN_BOARD_SCL);
   #endif
  #else
    Wire.begin();
  #endif    
  }

  void attachDynamicPrefs(KeyValueStore* prefs) { }  // no-op

  // Temperature from ESP32 MCU
  float getMCUTemperature() override {
    uint32_t raw = 0;

    // To get and average the temperature so it is more accurate, especially in low temperature
    for (int i = 0; i < 4; i++) {
      raw += temperatureRead();
    }

    return raw / 4;
  }

  virtual void shutdownPeripherals();
  virtual void powerOff() override;
  virtual void enterDeepSleep(uint32_t secs) override;

#ifdef P_LORA_DIO_1
  uint32_t getIRQGpio() override {
    return P_LORA_DIO_1; // default for SX1262
  }
#endif

  void sleep(uint32_t secs) override {
    // Skip if not allow to sleep
    const uint32_t now = millis();
    if (inhibit_sleep_until != 0 && (int32_t)(now - inhibit_sleep_until) >= 0) {
      inhibit_sleep_until = 0;
    }
    if (inhibit_sleep || (inhibit_sleep_until != 0 && (int32_t)(inhibit_sleep_until - now) > 0)) {
      delay(1); // Give MCU to OTA to run
      return;
    }

    // Set GPIO wakeup
    gpio_num_t wakeupPin = (gpio_num_t)getIRQGpio();
    if (wakeupPin == GPIO_NUM_NC) {  // no radio IRQ pin to wake on
      delay(1);
      return;
    }

    // Configure timer wakeup
    if (secs > 0) {
      esp_sleep_enable_timer_wakeup(secs * 1000000ULL); // Wake up periodically to do scheduled jobs
    }

    // Disable CPU interrupt servicing
    portENTER_CRITICAL(&sleepMux);

    // Skip sleep if there is a LoRa packet
    if (gpio_get_level(wakeupPin) == HIGH) {
      portEXIT_CRITICAL(&sleepMux);
      delay(1);
      return;
    }

    // Configure GPIO wakeup
    esp_sleep_enable_gpio_wakeup();
    gpio_wakeup_enable(wakeupPin, GPIO_INTR_HIGH_LEVEL); // Wake up when receiving a LoRa packet
#if defined(PIN_USER_BTN) && (PIN_USER_BTN >= 0)
    gpio_wakeup_enable((gpio_num_t)PIN_USER_BTN, GPIO_INTR_LOW_LEVEL); // Wakeup when pressing button
#endif

    // MCU enters light sleep
    onBeforeLightSleep();
    const bool slept = esp_light_sleep_start() == ESP_OK;
    onAfterLightSleep(slept);

    // Avoid ISR flood during wakeup due to HIGH LEVEL interrupt
    gpio_wakeup_disable(wakeupPin);
    gpio_set_intr_type(wakeupPin, GPIO_INTR_POSEDGE);
#if defined(PIN_USER_BTN) && (PIN_USER_BTN >= 0)
    gpio_wakeup_disable((gpio_num_t)PIN_USER_BTN);
    gpio_set_intr_type((gpio_num_t)PIN_USER_BTN, GPIO_INTR_POSEDGE);

    // Check if waken up by PIN_USER_BTN
    if (gpio_get_level((gpio_num_t)PIN_USER_BTN) == LOW) {
        inhibit_sleep_until = millis() + 30000; // Do not sleep in the next 30s. Should be longer than OLED timeout
    }
#endif

    // Enable CPU interrupt servicing
    portEXIT_CRITICAL(&sleepMux);
  }

  // Sleep hooks run with interrupts disabled.
  virtual void onBeforeLightSleep() { }
  virtual void onAfterLightSleep(bool slept) { (void)slept; }

  uint8_t getStartupReason() const override { return startup_reason; }

#if defined(P_LORA_TX_LED)
  void onBeforeTransmit() override {
    digitalWrite(P_LORA_TX_LED, meshcoreBoardLedsEnabled() ? HIGH : LOW);
  }
  void onAfterTransmit() override {
    digitalWrite(P_LORA_TX_LED, LOW);   // turn TX LED off
  }
#elif defined(P_LORA_TX_NEOPIXEL_LED)
  #define NEOPIXEL_BRIGHTNESS    64  // white brightness (max 255)

  void onBeforeTransmit() override {
    const uint8_t brightness = meshcoreBoardLedsEnabled() ? NEOPIXEL_BRIGHTNESS : 0;
    neopixelWrite(P_LORA_TX_NEOPIXEL_LED, brightness, brightness, brightness);
  }
  void onAfterTransmit() override {
    neopixelWrite(P_LORA_TX_NEOPIXEL_LED, 0, 0, 0);   // turn TX neopixel off
  }
#endif

  uint16_t getBattMilliVolts() override {
    #ifdef PIN_VBAT_READ
    analogReadResolution(12);

    uint32_t raw = 0;
    for (int i = 0; i < 4; i++) {
      raw += analogReadMilliVolts(PIN_VBAT_READ);
    }
    raw = raw / 4;

    return (2 * raw);
  #else
    return 0;  // not supported
  #endif
  }

  const char* getManufacturerName() const override {
    return "Generic ESP32";
  }

  void reboot() override {
    esp_restart();
  }

  bool startOTAUpdate(const char* id, char reply[]) override;

  void setInhibitSleep(bool inhibit) {
    inhibit_sleep = inhibit;
  }

  uint32_t getResetReason() const override {
    return esp_reset_reason();
  }

  // https://docs.espressif.com/projects/esp-idf/en/v4.4.7/esp32/api-reference/system/system.html
  const char* getResetReasonString(uint32_t reason) {
    switch (reason) {
      case ESP_RST_UNKNOWN:
        return "Unknown or first boot";
      case ESP_RST_POWERON:
        return "Power-on reset";
      case ESP_RST_EXT:
        return "External reset";
      case ESP_RST_SW:
        return "Software reset";
      case ESP_RST_PANIC:
        return "Panic / exception reset";
      case ESP_RST_INT_WDT:
        return "Interrupt watchdog reset";
      case ESP_RST_TASK_WDT:
        return "Task watchdog reset";
      case ESP_RST_WDT:
        return "Other watchdog reset";
      case ESP_RST_DEEPSLEEP:
        return "Wake from deep sleep";
      case ESP_RST_BROWNOUT:
        return "Brownout (low voltage)";
      case ESP_RST_SDIO:
        return "SDIO reset";
      default:
        static char buf[40];
        snprintf(buf, sizeof(buf), "Unknown reset reason (%d)", reason);
        return buf;
    }
  }
};

// The time ESP32RTCClock restores after a reset, in RTC memory that a reset does
// not clear. Defined once, in ESP32Board.cpp: the inline members below run in
// every translation unit that uses them and must all see the same backup.
extern uint32_t _rtc_backup_time;
extern uint32_t _rtc_backup_magic;
// New magic invalidates backups produced from the former hardcoded 2026 seed.
#define RTC_BACKUP_MAGIC  0xAA55CC34

class ESP32RTCClock : public mesh::RTCClock {
  bool _time_trusted = false;
public:
  ESP32RTCClock() { }
  void begin() {
    esp_reset_reason_t reason = esp_reset_reason();
    if (reason == ESP_RST_DEEPSLEEP) {
      _time_trusted = _rtc_backup_magic == RTC_BACKUP_MAGIC &&
                      meshRtcTimestampPlausible(_rtc_backup_time);
      return;  // ESP-IDF preserves system time across deep sleep
    }
    // All other resets (power-on, crash, WDT, brownout) lose system time.
    // Restore only a trusted RTC backup; otherwise start explicitly untrusted.
    struct timeval tv;
    if (_rtc_backup_magic == RTC_BACKUP_MAGIC && meshRtcTimestampPlausible(_rtc_backup_time)) {
      tv.tv_sec = _rtc_backup_time;
      _time_trusted = true;
    } else {
      tv.tv_sec = 0;
      _time_trusted = false;
    }
    tv.tv_usec = 0;
    settimeofday(&tv, NULL);
  }
  uint32_t getCurrentTime() override {
    time_t _now;
    time(&_now);
    return _now;
  }
  bool isTimeTrusted() override {
    return _time_trusted && meshRtcTimestampPlausible(getCurrentTime());
  }
  void setCurrentTime(uint32_t time) override {
    struct timeval tv;
    tv.tv_sec = time;
    tv.tv_usec = 0;
    settimeofday(&tv, NULL);
    _time_trusted = meshRtcTimestampPlausible(time);
    if (_time_trusted) {
      _rtc_backup_time = time;
      _rtc_backup_magic = RTC_BACKUP_MAGIC;
    } else {
      _rtc_backup_time = 0;
      _rtc_backup_magic = 0;
    }
  }
  void setEstimatedTime(uint32_t time) override {
    if (isTimeTrusted()) return;
    struct timeval tv;
    tv.tv_sec = time;
    tv.tv_usec = 0;
    settimeofday(&tv, NULL);
    _time_trusted = false;
    _rtc_backup_time = 0;
    _rtc_backup_magic = 0;
  }
  void tick() override {
    time_t now;
    time(&now);
    if (_time_trusted && meshRtcTimestampPlausible((uint32_t)now) &&
        (uint32_t)now != _rtc_backup_time) {
      _rtc_backup_time = (uint32_t)now;
      _rtc_backup_magic = RTC_BACKUP_MAGIC;
    }
  }
};

#endif
