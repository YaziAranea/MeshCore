#pragma once

#include "DisplayDriver.h"
#include <Wire.h>
#include <Adafruit_GFX.h>
#define SSD1306_NO_SPLASH
#include <Adafruit_SSD1306.h>
#include <helpers/RefCountedDigitalPin.h>

#ifndef SSD1306_COMPACT_STYLE_PROFILE
  #if defined(HELTEC_LORA_V4_3_OLED) || defined(HELTEC_V4_R8_OLED) || defined(PROMICRO) || defined(HELTEC_LORA_V3)
    #define SSD1306_COMPACT_STYLE_PROFILE 1
  #else
    #define SSD1306_COMPACT_STYLE_PROFILE 0
  #endif
#endif

// Compact profiles use five styles over the shared 5x7 glyphs. Do not keep
// the much larger TFT bitmap tables through unreachable runtime fallbacks.
#ifndef SSD1306_USE_EMBEDDED_FONTS
  #define SSD1306_USE_EMBEDDED_FONTS (!SSD1306_COMPACT_STYLE_PROFILE)
#endif

#if !SSD1306_COMPACT_STYLE_PROFILE && !SSD1306_USE_EMBEDDED_FONTS
  #error "Non-compact SSD1306 profiles require embedded bitmap fonts"
#endif

#ifndef PIN_OLED_RESET
  #define PIN_OLED_RESET        21 // Reset pin # (or -1 if sharing Arduino reset pin)
#endif

#ifndef DISPLAY_ADDRESS
  #define DISPLAY_ADDRESS   0x3C
#endif

#if defined(PIN_OLED_CS) != defined(PIN_OLED_DC)
  #error "SPI OLED requires both PIN_OLED_CS and PIN_OLED_DC"
#endif

class SSD1306Display : public DisplayDriver {
  Adafruit_SSD1306 display;
  bool _isOn;
  uint8_t _color;
  uint8_t _text_size;
  bool _bold_text;
  uint8_t _ui_font;
  RefCountedDigitalPin* _peripher_power;

  bool i2c_probe(TwoWire& wire, uint8_t addr);
  bool useBoldStroke() const;
  bool useLegacyFont() const;
#if SSD1306_USE_EMBEDDED_FONTS
  const struct MeshcoreBitmapFont* currentFont() const;
  const struct MeshcoreBitmapGlyph* glyphForCodepoint(uint16_t codepoint) const;
#endif
  uint8_t fontLineHeight() const;
  uint16_t readCodepoint(const char*& str) const;
  uint16_t codepointWidth(uint16_t codepoint) const;
  void drawLegacyCodepoint(uint16_t codepoint);
  void drawCodepoint(uint16_t codepoint);
public:
  SSD1306Display(RefCountedDigitalPin* peripher_power=NULL) : DisplayDriver(128, 64), 
#if defined(PIN_OLED_CS) && defined(PIN_OLED_DC)
      display(128, 64, &SPI, PIN_OLED_DC, PIN_OLED_RESET, PIN_OLED_CS),
#else
      display(128, 64, &Wire, PIN_OLED_RESET),
#endif
      _peripher_power(peripher_power)
  {
    _isOn = false; 
    _text_size = 1;
    _bold_text = false;
    _ui_font = 0;
  }
  bool begin();

  bool isOn() override { return _isOn; }
  void turnOn() override;
  void turnOff() override;
  void clear() override;
  void startFrame(ColorVal bkg = UIColor::window_bkg) override;
  void setTextSize(int sz) override;
  void setBold(bool bold) override;
  uint8_t getTextLineHeight() const override { return fontLineHeight(); }
  int16_t getTextInkTop() const override;
  uint8_t getTextInkHeight() const override;
  void setUiFont(uint8_t font_id) override;
  uint8_t getUiFont() const override { return _ui_font; }
  uint8_t getUiFontCount() const override;
  const char* getUiFontName(uint8_t font_id) const override;
  void setColor(ColorVal c) override;
  void setCursor(int x, int y) override;
  void print(const char* str) override;
  void printWordWrap(const char* str, int max_width) override;
  void fillRect(int x, int y, int w, int h) override;
  void drawRect(int x, int y, int w, int h) override;
  void drawXbm(int x, int y, const uint8_t* bits, int w, int h) override;
  uint16_t getTextWidth(const char* str) override;
  void translateUTF8ToBlocks(char* dest, const char* src, size_t dest_size) override;
  void drawTextEllipsized(int x, int y, int max_width, const char* str) override;
  void endFrame() override;
};
