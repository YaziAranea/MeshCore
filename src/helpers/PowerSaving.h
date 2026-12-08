#pragma once

#include <Arduino.h>

// PowerSaving variant (ported from IoTThinks PowerSaving PS18: 62792bbb, 0161dea1,
// e3fd3b53, 44b26fb1, fff1adbc). Header-only: SmartUI keeps its own companion
// power-management code in examples/companion_radio/main.cpp, so only the USB
// helpers are needed here.

// Boards using HW USB CDC (USB Serial/JTAG peripheral: Heltec V4, XIAO S3/C3/C6...).
// Light sleep stops this peripheral and drops the USB serial link to the PC.
#if defined(ESP32_PLATFORM) && ARDUINO_USB_CDC_ON_BOOT == 1 && ARDUINO_USB_MODE == 1
#define ESP32_HW_USB_CDC 1
#else
#define ESP32_HW_USB_CDC 0
#endif

// Keep the MCU awake this long after the USB host disappears (debounce).
#define POWERSAVING_USB_UNPLUG_DELAY_MS 5000

class PowerSaving {
public:
  // True while a USB host (PC) is connected over HW USB CDC, and for
  // POWERSAVING_USB_UNPLUG_DELAY_MS after it disappears. A USB charger sends no
  // SOF frames, so it does not count. Always false without HW USB CDC.
  static bool isUsbHostConnected() {
#if ESP32_HW_USB_CDC
    static uint32_t last_plugged_ms = 0;
    static bool seen = false;
    if (Serial.isPlugged()) {  // PC detected: remember the time
      last_plugged_ms = millis();
      seen = true;
    }
    if (!seen) return false;   // never plugged to a PC since boot
    return (uint32_t)(millis() - last_plugged_ms) < POWERSAVING_USB_UNPLUG_DELAY_MS;
#else
    return false;
#endif
  }

  // True if the MCU must stay awake for USB.
  //  - ESP32 with HW USB CDC: while a PC is connected (keeps the serial console).
  //  - ESP32 USB companion with external UART or TinyUSB CDC: always (no reliable
  //    host detection, and sleeping drops/lags companion frames).
  //  - Repeaters / room servers / sensors with external UART or TinyUSB CDC, nRF52
  //    and other platforms: never.
  static bool hasUsbPendingWork() {
#if ESP32_HW_USB_CDC
    return isUsbHostConnected();
#elif defined(ESP32_PLATFORM) && defined(ENABLE_USB_INTERFACE)
    return true;
#else
    return false;
#endif
  }
};
