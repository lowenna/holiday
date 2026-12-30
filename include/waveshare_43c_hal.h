#pragma once
#ifdef BOARD_WAVESHARE_43C

#include <Arduino.h>
#include <Wire.h>
#include <LittleFS.h>
#include <LovyanGFX.hpp>
#include <lgfx/v1/platforms/esp32s3/Panel_RGB.hpp>
#include <lgfx/v1/platforms/esp32s3/Bus_RGB.hpp>
#include <lgfx/v1/touch/Touch_GT911.hpp>

class LGFX_Waveshare43C : public lgfx::LGFX_Device
{
  lgfx::Bus_RGB     _bus_instance;
  lgfx::Panel_RGB   _panel_instance;
  lgfx::Touch_GT911 _touch_instance;

public:
  LGFX_Waveshare43C(void)
  {
    if (true)
    {
      auto cfg = _bus_instance.config();
      cfg.panel = &_panel_instance;

      // Blue (B0..B4)
      cfg.pin_d0  = 14;
      cfg.pin_d1  = 38;
      cfg.pin_d2  = 18;
      cfg.pin_d3  = 17;
      cfg.pin_d4  = 10;

      // Green (G0..G5)
      cfg.pin_d5  = 39;
      cfg.pin_d6  = 0;
      cfg.pin_d7  = 45;
      cfg.pin_d8  = 48;
      cfg.pin_d9  = 47;
      cfg.pin_d10 = 21;

      // Red (R0..R4)
      cfg.pin_d11 = 1;
      cfg.pin_d12 = 2;
      cfg.pin_d13 = 42;
      cfg.pin_d14 = 41;
      cfg.pin_d15 = 40;

      cfg.pin_henable = 5;
      cfg.pin_vsync   = 3;
      cfg.pin_hsync   = 46;
      cfg.pin_pclk    = 7;
      cfg.freq_write  = 14000000;

      cfg.hsync_polarity    = 0;
      cfg.hsync_front_porch = 8;
      cfg.hsync_pulse_width = 4;
      cfg.hsync_back_porch  = 8;

      cfg.vsync_polarity    = 0;
      cfg.vsync_front_porch = 8;
      cfg.vsync_pulse_width = 4;
      cfg.vsync_back_porch  = 8;

      cfg.pclk_active_neg   = 1;
      cfg.de_idle_high      = 0;
      cfg.pclk_idle_high    = 0;

      _bus_instance.config(cfg);
      _panel_instance.setBus(&_bus_instance);
    }

    {
      auto cfg = _panel_instance.config();
      cfg.memory_width  = 800;
      cfg.memory_height = 480;
      cfg.panel_width   = 800;
      cfg.panel_height  = 480;
      cfg.offset_x      = 0;
      cfg.offset_y      = 0;
      _panel_instance.config(cfg);
    }

    {
      auto cfg = _touch_instance.config();
      cfg.x_min      = 0;
      cfg.x_max      = 799;
      cfg.y_min      = 0;
      cfg.y_max      = 479;
      cfg.pin_int    = 4;
      cfg.pin_rst    = -1; // Reset via CH422G EXIO1
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.i2c_port   = 0;
      cfg.pin_sda    = 8;
      cfg.pin_scl    = 9;
      cfg.freq       = 400000;
      cfg.i2c_addr   = 0x5D;
      _touch_instance.config(cfg);
      _panel_instance.setTouch(&_touch_instance);
    }

    setPanel(&_panel_instance);
  }

  bool hasTouchHardware()
  {
    static int8_t cached = -1;
    if (cached < 0) {
      pinMode(8, INPUT_PULLUP);
      pinMode(9, INPUT_PULLUP);
      delayMicroseconds(50);
      if (digitalRead(8) == LOW || digitalRead(9) == LOW) {
        cached = 0;
        return false;
      }
      if (!Wire.begin(8, 9)) {
        cached = 0;
        return false;
      }
      Wire.setTimeOut(50);

      // Check if CH422G I/O expander is present (real Waveshare 4.3C board vs bare DevKitC-1)
      Wire.beginTransmission(0x24);
      if (Wire.endTransmission() == 0) {
        // Put CH422G EXIO0..7 into push-pull output mode
        Wire.beginTransmission(0x24);
        Wire.write(0x01);
        Wire.endTransmission();

        // Deterministic GT911 address selection:
        // Hold TP_INT (GPIO 4) LOW while pulsing TP_RST (EXIO1) LOW -> HIGH to lock address 0x5D
        pinMode(4, OUTPUT);
        digitalWrite(4, LOW);

        // Assert TP_RST LOW (bit 1 = 0), keep LCD_RST (bit 3) & SD_CS (bit 4) HIGH, USB_SEL (bit 5) LOW
        Wire.beginTransmission(0x38);
        Wire.write((1 << 3) | (1 << 4));
        Wire.endTransmission();
        delay(10);

        // Release TP_RST HIGH (bit 1 = 1) + Backlight ON (bit 2 = 1) while GPIO 4 is still LOW
        Wire.beginTransmission(0x38);
        Wire.write((1 << 1) | (1 << 2) | (1 << 3) | (1 << 4));
        Wire.endTransmission();
        delay(8);

        // Release TP_INT to floating input and wait 55ms per Goodix GT911 datasheet
        pinMode(4, INPUT);
        delay(55);
      }

      Wire.beginTransmission(0x5D);
      bool ok5d = (Wire.endTransmission() == 0);
      Wire.beginTransmission(0x14);
      bool ok14 = (Wire.endTransmission() == 0);
      cached = (ok5d || ok14) ? 1 : 0;
    }
    return cached == 1;
  }

  template <typename T> bool getTouch(T *x, T *y)
  {
    if (!hasTouchHardware()) return false;
    return lgfx::LGFX_Device::getTouch(x, y);
  }

  // TFT_eSPI compatibility shims
  uint16_t alphaBlend(uint8_t alpha, uint16_t fgc, uint16_t bgc)
  {
    uint32_t fg = (fgc | (fgc << 16)) & 0x07E0F81FUL;
    uint32_t bg = (bgc | (bgc << 16)) & 0x07E0F81FUL;
    uint32_t res = ((((fg - bg) * (alpha >> 3)) >> 5) + bg) & 0x07E0F81FUL;
    return (uint16_t)((res >> 16) | res);
  }

  void drawArc(int32_t x, int32_t y, int32_t r, int32_t ir,
               float startAngle, float endAngle,
               uint32_t fg_color, uint32_t bg_color, bool smooth = true)
  {
    (void)bg_color;
    (void)smooth;
    lgfx::LGFX_Device::drawArc(x, y, r, ir, startAngle, endAngle, fg_color);
  }

  void setViewport(int32_t x, int32_t y, int32_t w, int32_t h, bool vpDatum = true)
  {
    (void)vpDatum;
    setClipRect(x, y, w, h);
  }

  void resetViewport()
  {
    clearClipRect();
  }

  void setTextFont(uint8_t font)
  {
    if (font < 8) setFont(lgfx::v1::fontdata[font]);
  }
  void setFreeFont(const lgfx::v1::IFont *font = nullptr) { setFont(font); }
  void setFreeFont(int font)
  {
    setFont((font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Device::drawString;
  size_t drawString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    const lgfx::v1::IFont *prev = getFont();
    setFont(font < 8 ? lgfx::v1::fontdata[font] : nullptr);
    size_t r = lgfx::LGFX_Device::drawString(string, x, y);
    setFont(prev);
    return r;
  }
  size_t drawString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return drawString(string.c_str(), x, y, font);
  }

  using lgfx::LGFX_Device::drawCentreString;
  size_t drawCentreString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string, x, y, lgfx::v1::textdatum_t::top_center, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }
  size_t drawCentreString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string.c_str(), x, y, lgfx::v1::textdatum_t::top_center, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Device::drawRightString;
  size_t drawRightString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string, x, y, lgfx::v1::textdatum_t::top_right, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }
  size_t drawRightString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string.c_str(), x, y, lgfx::v1::textdatum_t::top_right, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Device::textWidth;
  int32_t textWidth(const char *string, int font)
  {
    return lgfx::LGFX_Device::textWidth(string, (font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }
  int32_t textWidth(const String &string, int font)
  {
    return lgfx::LGFX_Device::textWidth(string, (font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }
};

using TFT_eSPI = LGFX_Waveshare43C;
extern LGFX_Waveshare43C tft;
static bool ws43cHasPsram = false;

class TFT_eSprite : public lgfx::LGFX_Sprite
{
public:
  explicit TFT_eSprite(lgfx::LovyanGFX *parent) : lgfx::LGFX_Sprite(parent)
  {
    setPsram(true);
  }
  void loadFont(const uint8_t *fontData) { if (fontData) lgfx::LGFX_Sprite::loadFont(fontData); }
  void unloadFont() { lgfx::LGFX_Sprite::unloadFont(); }

  using lgfx::LGFX_Sprite::pushSprite;
  void pushSprite(int32_t tx, int32_t ty)
  {
    if (!getBuffer() || !getParent()) return;
    lgfx::LGFX_Sprite::pushSprite(tx, ty);
  }
  void pushSprite(int32_t tx, int32_t ty, int32_t sx, int32_t sy, int32_t sw, int32_t sh)
  {
    auto *dst = getParent();
    if (!dst || !getBuffer()) return;
    if (sx == 0 && sy == 0 && sw == width() && sh == height()) { lgfx::LGFX_Sprite::pushSprite(tx, ty); return; }
    dst->setClipRect(tx, ty, sw, sh);
    lgfx::LGFX_Sprite::pushSprite(tx - sx, ty - sy);
    dst->clearClipRect();
  }
  uint16_t alphaBlend(uint8_t alpha, uint16_t fgc, uint16_t bgc)
  {
    uint32_t fg = (fgc | (fgc << 16)) & 0x07E0F81FUL;
    uint32_t bg = (bgc | (bgc << 16)) & 0x07E0F81FUL;
    uint32_t res = ((((fg - bg) * (alpha >> 3)) >> 5) + bg) & 0x07E0F81FUL;
    return (uint16_t)((res >> 16) | res);
  }

  void setTextFont(uint8_t font)
  {
    if (font < 8) setFont(lgfx::v1::fontdata[font]);
  }
  void setFreeFont(const lgfx::v1::IFont *font = nullptr) { setFont(font); }
  void setFreeFont(int font)
  {
    setFont((font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Sprite::drawString;
  size_t drawString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string, x, y, _text_style.datum, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }
  size_t drawString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string.c_str(), x, y, _text_style.datum, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Sprite::drawCentreString;
  size_t drawCentreString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string, x, y, lgfx::v1::textdatum_t::top_center, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }
  size_t drawCentreString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string.c_str(), x, y, lgfx::v1::textdatum_t::top_center, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Sprite::drawRightString;
  size_t drawRightString(const char *string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string, x, y, lgfx::v1::textdatum_t::top_right, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }
  size_t drawRightString(const String &string, int32_t x, int32_t y, uint8_t font)
  {
    return draw_string(string.c_str(), x, y, lgfx::v1::textdatum_t::top_right, font < 8 ? lgfx::v1::fontdata[font] : nullptr);
  }

  using lgfx::LGFX_Sprite::textWidth;
  int32_t textWidth(const char *string, int font)
  {
    return lgfx::LGFX_Sprite::textWidth(string, (font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }
  int32_t textWidth(const String &string, int font)
  {
    return lgfx::LGFX_Sprite::textWidth(string, (font >= 0 && font < 8) ? lgfx::v1::fontdata[font] : nullptr);
  }
};

struct TJpgDecCompat
{
  typedef bool (*SketchCallback)(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap);
  lgfx::LGFX_Sprite *_targetSpr = nullptr;
  void setTargetSprite(lgfx::LGFX_Sprite *spr) { _targetSpr = spr; }
  void setJpgScale(uint8_t) {}
  void setSwapBytes(bool) {}
  void setCallback(SketchCallback) {}
  void drawJpg(int32_t x, int32_t y, const uint8_t *jpg_data, size_t jpg_len) {
    float sx = 1.0f, sy = 1.0f;
    if (jpg_len > 20 && jpg_data[0] == 0xFF && jpg_data[1] == 0xD8) {
      for (size_t i = 2; i + 8 < jpg_len; ) {
        if (jpg_data[i] != 0xFF) break;
        uint8_t m = jpg_data[i + 1];
        uint16_t len = (jpg_data[i + 2] << 8) | jpg_data[i + 3];
        if ((m == 0xC0 || m == 0xC1 || m == 0xC2) && i + 9 < jpg_len) {
          uint16_t jh = (jpg_data[i + 5] << 8) | jpg_data[i + 6];
          uint16_t jw = (jpg_data[i + 7] << 8) | jpg_data[i + 8];
          if (jw > 0 && jh > 0 && (jw != 800 || jh != 480) && x == 0) {
            sx = 800.0f / (float)jw;
            sy = 480.0f / (float)jh;
          }
          break;
        }
        if (len < 2) break;
        i += 2 + len;
      }
    }
    if (_targetSpr != nullptr) {
      _targetSpr->drawJpg(jpg_data, jpg_len, x, y, 0, 0, 0, 0, sx, sy);
    } else {
      tft.drawJpg(jpg_data, jpg_len, x, y, 0, 0, 0, 0, sx, sy);
    }
  }
  void drawFsJpg(int32_t x, int32_t y, const char *path, fs::FS &fs = LittleFS)
  {
    drawJpgFile(fs, path, x, y);
  }
  void drawJpgFile(fs::FS &fs, const char *path, int32_t x = 0, int32_t y = 0) {
    File f = fs.open(path, "r");
    if (!f) return;
    size_t sz = f.size();
    uint8_t *buf = (uint8_t *)ps_malloc(sz);
    if (!buf) {
      f.close();
      if (_targetSpr != nullptr) _targetSpr->drawJpgFile(fs, path, x, y);
      else tft.drawJpgFile(fs, path, x, y);
      return;
    }
    size_t got = f.read(buf, sz);
    f.close();
    if (got == sz) drawJpg(x, y, buf, sz);
    free(buf);
  }
};static TJpgDecCompat TJpgDec;

inline void ws43cSetBacklight(bool on)
{
  static int8_t hasCh422g = -1;
  if (hasCh422g == 0) return;
  if (hasCh422g < 0) {
    pinMode(8, INPUT_PULLUP);
    pinMode(9, INPUT_PULLUP);
    delayMicroseconds(50);
    if (digitalRead(8) == LOW || digitalRead(9) == LOW || !Wire.begin(8, 9)) {
      hasCh422g = 0;
      return;
    }
    Wire.setTimeOut(50);
    Wire.beginTransmission(0x24);
    hasCh422g = (Wire.endTransmission() == 0) ? 1 : 0;
    if (hasCh422g == 0) return;
  }
  Wire.beginTransmission(0x24);
  Wire.write(0x01); // CH422G output mode
  Wire.endTransmission();

  Wire.beginTransmission(0x38);
  // EXIO1 (TP_RST)=1, EXIO2 (DISP/BL)=on, EXIO3 (LCD_RST)=1, EXIO4 (SD_CS)=1, EXIO5 (USB_SEL)=0
  uint8_t mask = (1 << 1) | (1 << 3) | (1 << 4) | (on ? (1 << 2) : 0);
  Wire.write(mask);
  Wire.endTransmission();
}

#endif // BOARD_WAVESHARE_43C

