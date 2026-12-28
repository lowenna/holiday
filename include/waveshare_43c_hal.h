#pragma once
#include <Arduino.h>
#include <FS.h>
#include <stddef.h>
#include <stdint.h>

// Standard RGB565 color definitions normally provided by TFT_eSPI
#ifndef TFT_BLACK
#define TFT_BLACK       0x0000
#define TFT_NAVY        0x000F
#define TFT_DARKGREEN   0x03E0
#define TFT_DARKCYAN    0x03EF
#define TFT_MAROON      0x7800
#define TFT_PURPLE      0x780F
#define TFT_OLIVE       0x7BE0
#define TFT_LIGHTGREY   0xD69A
#define TFT_DARKGREY    0x7BEF
#define TFT_BLUE        0x001F
#define TFT_GREEN       0x07E0
#define TFT_CYAN        0x07FF
#define TFT_RED         0xF800
#define TFT_MAGENTA     0xF81F
#define TFT_YELLOW      0xFFE0
#define TFT_WHITE       0xFFFF
#define TFT_ORANGE      0xFDA0
#define TFT_GREENYELLOW 0xB7E0
#define TFT_PINK        0xFE19
#define TFT_BROWN       0x9A60
#define TFT_GOLD        0xFEA0
#define TFT_SILVER      0xC618
#define TFT_SKYBLUE     0x867D
#define TFT_VIOLET      0x915C
#endif

// Text alignment datums
#ifndef TL_DATUM
#define TL_DATUM 0
#define TC_DATUM 1
#define TR_DATUM 2
#define ML_DATUM 3
#define MC_DATUM 4
#define MR_DATUM 5
#define BL_DATUM 6
#define BC_DATUM 7
#define BR_DATUM 8
#endif

// Stub font descriptors
struct GFXfont {};
extern GFXfont FreeSansBold12pt7b;

// Headless stub for TFT_eSPI on Waveshare ESP32-S3-Touch-LCD-4.3C-BOX
class TFT_eSPI
{
public:
  void init() {}
  void setRotation(uint8_t) {}
  void fillScreen(uint32_t) {}
  void setSwapBytes(bool) {}
  void startWrite() {}
  void endWrite() {}
  void writecommand(uint8_t) {}
  void writedata(uint8_t) {}
  void setViewport(int32_t, int32_t, int32_t, int32_t, bool = true) {}
  void resetViewport() {}
  void setFreeFont(const GFXfont * = nullptr) {}
  void setTextFont(uint8_t) {}
  void setTextSize(uint8_t) {}
  void setTextDatum(uint8_t) {}
  void setTextPadding(uint16_t) {}
  void setTextColor(uint16_t, uint16_t = 0) {}
  void setCursor(int16_t, int16_t) {}
  void println(const char *) {}
  void println(const String &) {}
  void loadFont(const uint8_t *) {}
  void unloadFont() {}
  int16_t fontHeight() { return 24; }
  int16_t textWidth(const String &s, uint8_t = 1) { return (int16_t)(s.length() * 8); }
  int16_t textWidth(const char *s, uint8_t = 1) { return s ? (int16_t)(strlen(s) * 8) : 0; }
  void drawString(const String &, int32_t, int32_t, uint8_t = 1) {}
  void drawString(const char *, int32_t, int32_t, uint8_t = 1) {}
  void drawCentreString(const String &, int32_t, int32_t, uint8_t = 1) {}
  void drawCentreString(const char *, int32_t, int32_t, uint8_t = 1) {}
  void drawPixel(int32_t, int32_t, uint32_t) {}
  void drawLine(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawFastHLine(int32_t, int32_t, int32_t, uint32_t) {}
  void drawFastVLine(int32_t, int32_t, int32_t, uint32_t) {}
  void drawRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void fillRect(int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawRoundRect(int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void fillRoundRect(int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawCircle(int32_t, int32_t, int32_t, uint32_t) {}
  void fillCircle(int32_t, int32_t, int32_t, uint32_t) {}
  void drawEllipse(int16_t, int16_t, int32_t, int32_t, uint16_t) {}
  void fillEllipse(int16_t, int16_t, int32_t, int32_t, uint16_t) {}
  void drawTriangle(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void fillTriangle(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) {}
  void drawArc(int32_t, int32_t, int32_t, int32_t, uint32_t, uint32_t, uint32_t, uint32_t, bool = true) {}
  void pushImage(int32_t, int32_t, int32_t, int32_t, uint16_t *) {}
  void readRectRGB(int32_t, int32_t, int32_t, int32_t, uint8_t *buf)
  {
    if (buf) memset(buf, 0x18, 320 * 3);
  }
  uint16_t color565(uint8_t r, uint8_t g, uint8_t b)
  {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  }
  uint16_t alphaBlend(uint8_t alpha, uint16_t fgc, uint16_t bgc)
  {
    return (alpha > 128) ? fgc : bgc;
  }
};

// Headless stub for TFT_eSprite
class TFT_eSprite : public TFT_eSPI
{
public:
  explicit TFT_eSprite(TFT_eSPI *) {}
  void setColorDepth(int8_t) {}
  void *createSprite(int16_t w, int16_t h, uint8_t = 1)
  {
    _w = w;
    _h = h;
    return this;
  }
  void deleteSprite()
  {
    _w = 0;
    _h = 0;
  }
  int16_t width() { return _w; }
  int16_t height() { return _h; }
  void fillSprite(uint32_t) {}
  uint16_t readPixel(int32_t, int32_t) { return 0x18E3; }
  void pushSprite(int32_t, int32_t) {}
  void pushSprite(int32_t, int32_t, int32_t, int32_t, int32_t, int32_t) {}
private:
  int16_t _w = 0;
  int16_t _h = 0;
};

// Headless stub for TJpg_Decoder
typedef bool (*SketchCallback)(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap);
class TJpg_Decoder
{
public:
  void setCallback(SketchCallback) {}
  uint16_t drawJpg(int32_t, int32_t, const uint8_t *, uint32_t) { return 0; }
  uint16_t drawFsJpg(int32_t, int32_t, const char *, fs::FS &) { return 0; }
};
extern TJpg_Decoder TJpgDec;

// Headless stub for XPT2046_Touchscreen
class TS_Point
{
public:
  int16_t x = 0, y = 0, z = 0;
};

class XPT2046_Touchscreen
{
public:
  explicit XPT2046_Touchscreen(uint8_t, uint8_t = 255) {}
  bool begin() { return true; }
  void setRotation(uint8_t) {}
  bool touched() { return false; }
  TS_Point getPoint() { return TS_Point{}; }
};
