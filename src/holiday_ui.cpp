#include "display_config.h"
#include "holiday_ui.h"
#include "ui_widgets.h"
#include "nvs_config.h"
#include "touch_backlight.h"
#include "boot_wifi.h"
#include "audio.h"
#include "iss.h"
#include "planets.h"
#include "f1.h"
#include "fw_version.h"
#include "maldives.h"
#include "NotoSansBold36.h"
#include "NotoSansBold48Digits.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#ifndef BOARD_WAVESHARE_43C
#include <TJpg_Decoder.h>
#endif

extern TFT_eSPI tft;
extern WebServer otaServer;
extern Preferences prefs;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;

extern char gHour[3], gMins[3], gDay[3], gMonth[3], gYear[5];
extern char gWhere[21], gHomeWhere[21];
extern bool gSoundEnabled, gWeatherEnabled, gDimmerEnabled, gIslandPlusOne, gRainAsPercent;
extern time_t rawhol;
extern char otaHostname[24];
extern uint32_t gMaxLoopMs;

extern uint16_t gClockColor565;
extern bool gClockColorIsBright;
extern bool gHasValidFlashBg;
extern long getEffectiveDestOffsetSec();
extern void playBeep(uint16_t freq, uint16_t durMs);

extern portMUX_TYPE gWeatherMux;
extern String weatherTempStr, weatherCondStr;
extern bool weatherGeoFailed, homeGeoFailed, hasDestUtcOffset;
extern bool isForecastPillVisible;
extern void hideForecastPill();
extern int16_t WHERE_Y;

constexpr int16_t SCREEN_W = DISP_W;
constexpr int16_t SCREEN_H = DISP_H;
constexpr int16_t TOP_BAR_H = (DISP_W >= 600) ? 44 : 24;

int countdownClockMode = 0;
bool isClockModePillVisible = false;
unsigned long clockModePillShownMs = 0;

static TFT_eSprite *gSliceSpritePtr = nullptr;

static int16_t gSliceMaxH = 0;

// TJpgDec callback for full-screen background rendering
static bool tftOutputMainBg(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= SCREEN_H) return false;
  #if defined(BOARD_WAVESHARE_43C)
  if (DISP_W >= 600)
  {
    int16_t dx0 = (int16_t)((x * DISP_W) / 320);
    int16_t dx1 = (int16_t)(((x + w) * DISP_W) / 320);
    int16_t dy0 = (int16_t)((y * DISP_H) / 240);
    int16_t dy1 = (int16_t)(((y + h) * DISP_H) / 240);
    int16_t dw = dx1 - dx0;
    int16_t dh = dy1 - dy0;
    for (int16_t py = 0; py < dh; py++)
    {
      int16_t sy = (int16_t)((py * h) / dh);
      const uint16_t *srcRow = bitmap + sy * w;
      for (int16_t px = 0; px < dw; px++)
      {
        int16_t sx = (int16_t)((px * w) / dw);
        tft.drawPixel(dx0 + px, dy0 + py, srcRow[sx]);
      }
    }
  }
  else
#endif
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}

// TJpgDec callback for sliced sprite background decoding
static bool tftOutputBgSlice(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= gSliceMaxH || gSliceSpritePtr == nullptr) return false;
  gSliceSpritePtr->pushImage(x, y, w, h, bitmap);
  return true;
}

// Draws the active background JPEG (LittleFS custom/preset or PROGMEM Maldives)
void drawStaticBackgroundImage()
{
  TJpgDec.setCallback(tftOutputMainBg);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg"))
    TJpgDec.drawFsJpg(0, 0, "/bg.jpg", LittleFS);
  else
    TJpgDec.drawJpg(0, 0, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
}

// Decodes a horizontal slice of the background JPEG into a sprite for flicker-free overlays
void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH)
{
  spr.setSwapBytes(true);
  spr.setSwapBytes(true);
  spr.fillSprite(TFT_BLACK);
  gSliceSpritePtr = &spr;
  gSliceMaxH = sliceH;
  TJpgDec.setCallback(tftOutputBgSlice);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg"))
    TJpgDec.drawFsJpg(0, -screenY, "/bg.jpg", LittleFS);
  else
    TJpgDec.drawJpg(0, -screenY, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
  gSliceSpritePtr = nullptr;
  spr.setSwapBytes(false);
}

// Streams the PROGMEM built-in Maldives JPEG to the HTTP server
void sendBuiltinBgJpg(WebServer &srv)
{
  srv.send_P(200, "image/jpeg", (const char *)maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
}

// Allocates persistent top-bar and foreground sprites
void initSprites()
{
  topTimeSprite.deleteSprite();
  topTimeSprite.setColorDepth(16);
  topTimeSprite.createSprite(SCREEN_W, TOP_BAR_H);
  topTimeSprite.setSwapBytes(true);

  countdownFgSprite.deleteSprite();
  countdownFgSprite.setColorDepth(16);
  countdownFgSprite.createSprite(SCREEN_W, (DISP_W >= 600) ? 72 : 32);
  countdownFgSprite.setSwapBytes(true);
}

// Draws 4-bar Wi-Fi signal strength indicator onto topTimeSprite
void drawWifiSignalBars(int x, int y)
{
  int32_t rssi = WiFi.RSSI();
  int bars = 0;
  uint16_t activeCol = TFT_GREEN;
  if (WiFi.status() == WL_CONNECTED)
  {
    if (rssi >= -55) { bars = 4; activeCol = TFT_GREEN; }
    else if (rssi >= -67) { bars = 3; activeCol = TFT_GREEN; }
    else if (rssi >= -78) { bars = 2; activeCol = TFT_YELLOW; }
    else { bars = 1; activeCol = TFT_RED; }
  }
  for (int i = 0; i < 4; i++)
  {
    int barH = 3 + (i * 3);
    int barX = x + (i * 4);
    int barY = y + (13 - barH);
    if (i < bars)
      topTimeSprite.fillRect(barX, barY, 3, barH, activeCol);
    else
    {
      uint16_t bgPix = topTimeSprite.readPixel(barX + 1, barY + (barH / 2));
      topTimeSprite.fillRect(barX, barY, 3, barH, tft.alphaBlend(110, TFT_LIGHTGREY, bgPix));
    }
  }
}

// Draws the 8-tooth translucent Settings gear icon on topTimeSprite
void drawSettingsGearIcon(TFT_eSprite &spr, int cx, int cy, uint16_t col)
{
  uint16_t centerBg = spr.readPixel(cx, cy);
  for (int i = 0; i < 8; i++)
  {
    float rad = (i * 45.0f) * 0.0174533f;
    spr.fillRoundRect(cx + (int)roundf(cosf(rad) * 7.2f) - 1,
                      cy + (int)roundf(sinf(rad) * 7.2f) - 1, 3, 3, 1, col);
  }
  spr.fillCircle(cx, cy, 6, col);
  spr.drawCircle(cx, cy, 5, 0x4208);
  spr.fillCircle(cx, cy, 2, centerBg);
  spr.drawCircle(cx, cy, 3, 0x7BEF);
}

// Renders the frosted top status bar with Wi-Fi bars, weather/Day N, and gear icon
void displayCurrentTimeSprite(time_t rawLocal)
{
  fillSpriteWithMaldivesSlice(topTimeSprite, 0, TOP_BAR_H);
  uint32_t lumSum = 0, samples = 0;
  for (int16_t y = 2; y < TOP_BAR_H - 2; y += 3)
  {
    for (int16_t x = 4; x < SCREEN_W - 4; x += 8)
    {
      uint16_t p = topTimeSprite.readPixel(x, y);
      lumSum += ((((p >> 11) & 0x1F) << 3) * 77 + (((p >> 5) & 0x3F) << 2) * 150 + ((p & 0x1F) << 3) * 29) >> 8;
      samples++;
    }
  }
  uint8_t rowAlpha = (uint8_t)constrain(map((int)(samples ? lumSum / samples : 128), 30, 210, 145, 195), 145, 195);
  for (int16_t y = 0; y < TOP_BAR_H - 1; y++)
    for (int16_t x = 0; x < SCREEN_W; x++)
      topTimeSprite.drawPixel(x, y, tft.alphaBlend(rowAlpha, 0x0008, topTimeSprite.readPixel(x, y)));
  for (int16_t x = 0; x < SCREEN_W; x++)
    topTimeSprite.drawPixel(x, TOP_BAR_H - 1, tft.alphaBlend(135, TFT_DARKCYAN, topTimeSprite.readPixel(x, TOP_BAR_H - 1)));

  const int16_t midY = TOP_BAR_H / 2;
  drawWifiSignalBars(5, midY - 7);
  topTimeSprite.setFreeFont(nullptr);
  topTimeSprite.setTextFont(2);
  topTimeSprite.setTextSize(1);
  topTimeSprite.setTextDatum(ML_DATUM);

  auto drawOutlined = [&](const String &txt, int16_t tx, int16_t ty, uint16_t fg) {
    topTimeSprite.setTextColor(0x0008);
    topTimeSprite.drawString(txt, tx + 1, ty + 1, 2);
    topTimeSprite.setTextColor(fg);
    topTimeSprite.drawString(txt, tx, ty, 2);
  };

  int x = 27;
  const int maxX = SCREEN_W - 26;
  if (rawLocal > 1700000000L && rawhol > 0 && difftime(rawLocal, rawhol) >= 0)
  {
    String dayLbl = "Day " + String(((int)difftime(rawLocal, rawhol) / 86400) + 1);
    drawOutlined(dayLbl, x, midY, TFT_GOLD);
    x += topTimeSprite.textWidth(dayLbl, 2) + 8;
  }

  String snapTemp, snapCond;
  taskENTER_CRITICAL(&gWeatherMux);
  snapTemp = weatherTempStr; snapCond = weatherCondStr;
  taskEXIT_CRITICAL(&gWeatherMux);

  if ((weatherGeoFailed || homeGeoFailed) && x < maxX)
    drawOutlined(weatherGeoFailed ? "Destination not found" : "Home not found", x, midY, TFT_ORANGE);
  else if (gWeatherEnabled && snapTemp.length() > 0 && x < maxX)
  {
    drawOutlined(snapTemp, x, midY, TFT_WHITE);
    int tw = topTimeSprite.textWidth(snapTemp, 2);
    topTimeSprite.drawCircle(x + tw + 2, midY - 4, 3, TFT_BLACK);
    topTimeSprite.drawCircle(x + tw + 2, midY - 4, 2, TFT_WHITE);
    String cond = snapCond.startsWith("C ") ? snapCond.substring(2) : snapCond;
    String suf = "C " + cond;
    while (suf.length() > 0 && (x + tw + 6 + topTimeSprite.textWidth(suf, 2)) > maxX) suf.remove(suf.length() - 1);
    if (suf.length() > 0) drawOutlined(suf, x + tw + 6, midY, TFT_WHITE);
  }
  else if (x < maxX)
  {
    String ssid = WiFi.SSID();
    while (ssid.length() > 0 && (x + topTimeSprite.textWidth(ssid, 2)) > maxX) ssid.remove(ssid.length() - 1);
    drawOutlined(ssid, x, midY, TFT_WHITE);
  }

  topTimeSprite.setTextDatum(TL_DATUM);
  drawSettingsGearIcon(topTimeSprite, SCREEN_W - 13, midY, TFT_WHITE);
  topTimeSprite.pushSprite(0, 0);
}

// Convenience wrapper to refresh the top bar using current system time
void displaySSIDAndWhen()
{
  displayCurrentTimeSprite(time(nullptr));
}


// Draws the destination title (or next F1 session in F1 mode) over the photo background
void drawWhere(bool isArrived)
{
  Serial.printf("[UI-HOLIDAY] drawWhere='%s' W=%d H=%d\n", gWhere, DISP_W, DISP_H);
  String labelText = String(gWhere);
  String subPillText = "";
  if (gF1ModeEnabled)
  {
    F1SessionInfo nextSess = {};
    String gpTitle, locName;
    int rnd = 0, ssn = 2026;
    if (getNextF1Session(nextSess, gpTitle, locName, rnd, ssn))
    {
      labelText = (locName.length() > 0) ? locName : gpTitle;
      subPillText = "Next: " + String(nextSess.fullName);
    }
    else
    {
      labelText = "Formula 1";
      subPillText = f1FetchInProgress ? "Syncing schedule..." : "Waiting for F1 data";
    }
  }
  if (labelText.length() == 0) labelText = "Holiday";

  if (DISP_W >= 600)
  {
    int16_t boxY = TOP_BAR_H + 10;
    int16_t boxH = 58;
    tft.setFreeFont(nullptr);
    tft.setTextFont(4);
    tft.setTextSize(2);
    if (tft.textWidth(labelText, 4) > (SCREEN_W - 40))
    {
      tft.setTextSize(1);
    }
    tft.setTextDatum(MC_DATUM);
    int16_t cx = SCREEN_W / 2;
    int16_t cy = boxY + (boxH / 2);
    tft.setTextColor(0x0008);
    tft.drawString(labelText, cx + 2, cy + 2, 4);
    tft.setTextColor(gF1ModeEnabled ? TFT_WHITE : (isArrived ? TFT_GOLD : TFT_WHITE));
    tft.drawString(labelText, cx, cy, 4);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);

    if (gF1ModeEnabled && subPillText.length() > 0)
    {
      tft.setTextFont(2);
      int16_t pw = tft.textWidth(subPillText, 2) + 18, ph = 22, px = (SCREEN_W - pw) / 2, py = boxY + boxH + 4;
      tft.fillRoundRect(px, py, pw, ph, 11, 0x3000);
      tft.drawRoundRect(px, py, pw, ph, 11, UI_DANGER);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_WHITE, 0x3000);
      tft.drawString(subPillText, SCREEN_W / 2, py + (ph / 2), 2);
      tft.setTextDatum(TL_DATUM);
    }
    return;
  }

  tft.loadFont(NotoSansBold36);
  bool useSmooth = (tft.textWidth(labelText) <= 308);
  int16_t fontH = useSmooth ? tft.fontHeight() : 26;
  if (!useSmooth)
  {
    tft.unloadFont();
    tft.setFreeFont(&FreeSansBold12pt7b);
    tft.setTextSize(1);
  }

  int16_t boxY = constrain((int16_t)(gF1ModeEnabled ? (WHERE_Y - 12) : (WHERE_Y - 4)), (int16_t)(TOP_BAR_H + 1), (int16_t)80);
  int16_t boxH = min((int16_t)(fontH + 8), (int16_t)(88 - boxY));
  int16_t halfH = (boxH + 1) / 2;

  if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < halfH)
  {
    countdownFgSprite.deleteSprite();
    countdownFgSprite.setColorDepth(16);
    countdownFgSprite.createSprite(SCREEN_W, 32);
  }

  if (countdownFgSprite.width() == SCREEN_W && countdownFgSprite.height() >= halfH)
  {
    for (int half = 0; half < 2; half++)
    {
      int16_t yOff = half * halfH;
      int16_t curH = min(halfH, (int16_t)(boxH - yOff));
      if (curH <= 0) break;
      fillSpriteWithMaldivesSlice(countdownFgSprite, boxY + yOff, curH);
      uint16_t aaBg = countdownFgSprite.readPixel(SCREEN_W / 2, curH / 2);
      if (useSmooth) countdownFgSprite.loadFont(NotoSansBold36);
      else { countdownFgSprite.setFreeFont(&FreeSansBold12pt7b); countdownFgSprite.setTextSize(1); }
      countdownFgSprite.setTextDatum(MC_DATUM);
      int16_t cx = SCREEN_W / 2, cy = (boxH / 2) + 1 - yOff;
      countdownFgSprite.setTextColor(tft.alphaBlend(175, 0x0008, aaBg));
      countdownFgSprite.drawString(labelText, cx + 2, cy + 2);
      countdownFgSprite.setTextColor(gF1ModeEnabled ? TFT_WHITE : (isArrived ? TFT_GOLD : TFT_WHITE));
      countdownFgSprite.drawString(labelText, cx, cy);
      if (useSmooth) countdownFgSprite.unloadFont();
      countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, SCREEN_W, curH);
    }
  }
  if (useSmooth) tft.unloadFont(); else tft.setFreeFont(nullptr);
  tft.setTextDatum(TL_DATUM);

  if (gF1ModeEnabled && subPillText.length() > 0)
  {
    tft.setFreeFont(nullptr); tft.setTextFont(2); tft.setTextSize(1);
    int16_t pw = tft.textWidth(subPillText, 2) + 18, ph = 18, px = (SCREEN_W - pw) / 2, py = 65;
    tft.fillRoundRect(px, py, pw, ph, 9, 0x3000);
    tft.drawRoundRect(px, py, pw, ph, 9, UI_DANGER);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, 0x3000);
    tft.drawString(subPillText, SCREEN_W / 2, py + (ph / 2), 2);
    tft.setTextDatum(TL_DATUM);
  }
}

// Draws the main tabular countdown or destination/UK clock digits in two horizontal strips
void drawCountdownLeft(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawLocal)
{
  if (gF1ModeEnabled && !inDimClockMode) return;
  const bool bigCd = (DISP_W >= 600);
  const int16_t boxH = bigCd ? 116 : 52;
  const int16_t boxY = inDimClockMode ? ((SCREEN_H - boxH) / 2) : (bigCd ? 316 : 164);
  const int16_t halfH = boxH / 2;

  int activeMode = (isArrived && countdownClockMode == 0) ? 1 : countdownClockMode;
  uint16_t mainCol = inDimClockMode ? 0x5AEB : gClockColor565;
  uint16_t shadowCol = (inDimClockMode || gClockColorIsBright) ? 0x0008 : TFT_WHITE;

  char mainStr[20];
  if (activeMode == 0)
  {
    if (days > 0) snprintf(mainStr, sizeof(mainStr), "%d.%02d:%02d:%02d", constrain(days, 0, 999), hours, mins, secs);
    else snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", hours, mins, secs);
  }
  else
  {
    struct tm dispTm = {};
    if (activeMode == 1)
    {
      long effOffset = hasDestUtcOffset ? getEffectiveDestOffsetSec() : (18000L + (gIslandPlusOne ? 3600L : 0L));
      time_t destEp = rawLocal + effOffset;
      gmtime_r(&destEp, &dispTm);
    }
    else localtime_r(&rawLocal, &dispTm);
    snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", dispTm.tm_hour, dispTm.tm_min, dispTm.tm_sec);
  }

  int len = strlen(mainStr);
  bool compact = (len >= 11);
  const int16_t digitW = bigCd ? (compact ? 64 : 68) : (compact ? 27 : 28);
  const int16_t sepW = bigCd ? (compact ? 26 : 30) : (compact ? 11 : 13);
  int16_t totalW = 0;
  for (int i = 0; i < len; i++) totalW += (mainStr[i] == ':' || mainStr[i] == '.') ? sepW : digitW;
  const int16_t startX = (SCREEN_W - totalW) / 2;

  if (bigCd)
  {
    if (inDimClockMode) tft.fillRect(0, boxY, SCREEN_W, boxH, TFT_BLACK);
    else
    {
      if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < boxH)
      {
        countdownFgSprite.deleteSprite();
        countdownFgSprite.setColorDepth(16);
        countdownFgSprite.createSprite(SCREEN_W, boxH);
      }
      if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() != boxH) { countdownFgSprite.deleteSprite(); countdownFgSprite.setColorDepth(16); countdownFgSprite.createSprite(SCREEN_W, boxH); } fillSpriteWithMaldivesSlice(countdownFgSprite, boxY, boxH);
      countdownFgSprite.pushSprite(0, boxY);
    }
    tft.setFreeFont(nullptr);
    tft.setTextFont(7);
    tft.setTextSize(2);
    tft.setTextDatum(MC_DATUM);
    int16_t cy = boxY + (boxH / 2);

    auto drawDirectPass = [&](int16_t dx, int16_t dy, uint16_t fg) {
      int16_t cx = startX;
      char chStr[2] = {0, 0};
      for (int i = 0; i < len; i++)
      {
        char ch = mainStr[i];
        int16_t cellW = (ch == ':' || ch == '.') ? sepW : digitW;
        if (ch == ':' && !showColon) { cx += cellW; continue; }
        tft.setTextColor(fg);
        chStr[0] = ch;
        tft.drawString(chStr, cx + (cellW / 2) + dx, cy + dy, 7);
        cx += cellW;
      }
    };

    if (!inDimClockMode) drawDirectPass(3, 3, shadowCol);
    drawDirectPass(0, 0, mainCol);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);
    return;
  }

  if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < halfH)
  {
    countdownFgSprite.deleteSprite();
    countdownFgSprite.setColorDepth(16);
    if (countdownFgSprite.createSprite(SCREEN_W, halfH) == nullptr) return;
  }

  for (int half = 0; half < 2; half++)
  {
    int16_t yOff = half * halfH;
    if (inDimClockMode) countdownFgSprite.fillSprite(TFT_BLACK);
    else fillSpriteWithMaldivesSlice(countdownFgSprite, boxY + yOff, halfH);

    uint16_t aaBg = inDimClockMode ? TFT_BLACK : countdownFgSprite.readPixel(SCREEN_W / 2, halfH / 2);
    uint16_t shCol = tft.alphaBlend(185, shadowCol, aaBg);

    countdownFgSprite.loadFont(NotoSansBold48Digits);
    countdownFgSprite.setTextDatum(MC_DATUM);
    int16_t cy = (boxH / 2) + 1 - yOff;

    auto drawPass = [&](int16_t dx, int16_t dy, uint16_t fg) {
      int16_t cx = startX;
      char chStr[2] = {0, 0};
      for (int i = 0; i < len; i++)
      {
        char ch = mainStr[i];
        int16_t cellW = (ch == ':' || ch == '.') ? sepW : digitW;
        if (ch == ':' && !showColon) { cx += cellW; continue; }
        countdownFgSprite.setTextColor(fg);
        chStr[0] = ch;
        countdownFgSprite.drawString(chStr, cx + (cellW / 2) + dx, cy + dy);
        cx += cellW;
      }
    };

    if (!inDimClockMode) drawPass(2, 2, shCol);
    drawPass(0, 0, mainCol);
    countdownFgSprite.unloadFont();
    countdownFgSprite.setTextDatum(TL_DATUM);
    countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, SCREEN_W, halfH);
  }
}
// Hides the temporary clock-mode indicator pill
void hideClockModePill()
{
  if (!isClockModePillVisible) return;
  isClockModePillVisible = false;
  if (inDimClockMode) tft.fillRect(0, 152, SCREEN_W, 24, TFT_BLACK);
  else
  {
    const int16_t stripY = 218, stripH = SCREEN_H - stripY;
    fillSpriteWithMaldivesSlice(countdownFgSprite, stripY, stripH);
    countdownFgSprite.pushSprite(0, stripY, 0, 0, SCREEN_W, stripH);
  }
}

// Displays a translucent pill showing the active clock display mode for 2.5 seconds
void showClockModePill(bool isArrived)
{
  if (isForecastPillVisible) hideForecastPill();
  int activeMode = (isArrived && countdownClockMode == 0) ? 1 : countdownClockMode;
  String label = (activeMode == 1 && hasDestUtcOffset) ? (String(gWhere) + " Time")
               : ((activeMode == 1 || activeMode == 2) ? "UK Time" : "Countdown");

  int16_t stripY = inDimClockMode ? (SCREEN_H / 2 + 40) : (SCREEN_H - 26);
  int16_t stripH = inDimClockMode ? 24 : (SCREEN_H - stripY);
  int16_t pillY = inDimClockMode ? 3 : 2, pillH = 20;

  TFT_eSprite bgSpr(&tft), fgSpr(&tft);
  bgSpr.setColorDepth(16);
  if (bgSpr.createSprite(SCREEN_W, stripH) == nullptr) return;
  if (inDimClockMode) bgSpr.fillSprite(TFT_BLACK);
  else fillSpriteWithMaldivesSlice(bgSpr, stripY, stripH);

  fgSpr.setColorDepth(8);
  if (fgSpr.createSprite(SCREEN_W, stripH) == nullptr) { bgSpr.deleteSprite(); return; }
  fgSpr.fillSprite(TFT_BLACK);
  fgSpr.setFreeFont(nullptr); fgSpr.setTextFont(2); fgSpr.setTextSize(1);

  int16_t pillW = fgSpr.textWidth(label, 2) + 26;
  int16_t pillX = (SCREEN_W - pillW) / 2;
  fgSpr.fillRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_NAVY);
  fgSpr.drawRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_DARKCYAN);
  fgSpr.fillCircle(pillX + 10, pillY + (pillH / 2), 3, TFT_CYAN);
  fgSpr.setTextDatum(ML_DATUM);
  fgSpr.setTextColor(TFT_WHITE, TFT_NAVY);
  fgSpr.drawString(label, pillX + 18, pillY + (pillH / 2), 2);

  for (int16_t y = 0; y < stripH; y++)
    for (int16_t x = 0; x < SCREEN_W; x++)
    {
      uint16_t fgPix = fgSpr.readPixel(x, y);
      if (fgPix != TFT_BLACK)
        bgSpr.drawPixel(x, y, tft.alphaBlend((fgPix <= 0x001F) ? 95 : 225, fgPix, bgSpr.readPixel(x, y)));
    }
  fgSpr.deleteSprite();
  bgSpr.pushSprite(0, stripY);
  bgSpr.deleteSprite();
  isClockModePillVisible = true;
  clockModePillShownMs = millis();
}

// Cycles between Countdown, Destination Local Time, and UK Home Time
void cycleCountdownClockMode(bool isArrived)
{
  if (isArrived) countdownClockMode = (countdownClockMode == 2) ? 1 : 2;
  else
  {
    countdownClockMode = (countdownClockMode + 1) % 3;
    if (countdownClockMode == 1 && !hasDestUtcOffset) countdownClockMode = 2;
  }
  const int beeps[] = {784, 1047, 1319};
  playBeep(beeps[countdownClockMode], 45);
  showClockModePill(isArrived);
}

// Displays hardware memory, uptime, Wi-Fi signal, and firmware stats
void openSystemTelemetryScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();
  drawModernHeader("System Stats");

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 49);
  const int16_t backW = big ? 160 : 94;
  const int16_t backH = big ? 52 : 34;
  const int16_t backX = DISP_W - backW - (big ? 20 : 10);
  const int16_t btnY = footY + (big ? 12 : 6);

  tft.drawFastHLine(12, footY, DISP_W - 24, 0x3186);
  drawModernButton(backX, btnY, backW, backH, "Back", 0x6000, 0xF800, TFT_WHITE);

  auto renderStats = [&]() {
    tft.fillRect(0, hdrH + 2, DISP_W, footY - hdrH - 4, TFT_BLACK);
    const int16_t cardX = big ? 24 : 10;
    const int16_t cardW = DISP_W - (cardX * 2);
    const int16_t gap = big ? 16 : 6;
    const int16_t c1Y = hdrH + (big ? 16 : 4);
    const int16_t cardH = ((footY - c1Y - (big ? 16 : 7)) - gap) / 2;
    const int16_t c2Y = c1Y + cardH + gap;
    const int16_t rStep = big ? 36 : 20;
    const int16_t rOff = big ? 24 : 12;

    tft.fillRoundRect(cardX, c1Y, cardW, cardH, 8, 0x18E3);
    tft.drawRoundRect(cardX, c1Y, cardW, cardH, 8, 0x3186);
    tft.fillRoundRect(cardX, c2Y, cardW, cardH, 8, 0x18E3);
    tft.drawRoundRect(cardX, c2Y, cardW, cardH, 8, 0x3186);

    tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1);
    unsigned long upSec = millis() / 1000UL;
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, 0x18E3);
    tft.drawString("Hardware & Memory", cardX + 14, c1Y + rOff, fnt);
    tft.setTextColor(TFT_SILVER, 0x18E3);
    tft.drawString("Heap: " + String(ESP.getFreeHeap() / 1024) + " KB (Min " + String(ESP.getMinFreeHeap() / 1024) + " KB)", cardX + 14, c1Y + rOff + rStep, fnt);
    tft.drawString("PSRAM: " + String(ESP.getFreePsram() / 1024) + " KB  |  Up: " + String(upSec / 3600UL) + "h " + String((upSec % 3600UL) / 60UL) + "m", cardX + 14, c1Y + rOff + (rStep * 2), fnt);

    tft.setTextColor(0x3E7F, 0x18E3);
    tft.drawString("Network & Firmware", cardX + 14, c2Y + rOff, fnt);
    tft.setTextColor(TFT_SILVER, 0x18E3);
    String wifiLine = (WiFi.status() == WL_CONNECTED) ? (WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm)") : "Disconnected";
    tft.drawString("Wi-Fi: " + wifiLine, cardX + 14, c2Y + rOff + rStep, fnt);
    tft.drawString("FW: " + String(FW_VERSION) + "  |  MaxLoop: " + String(gMaxLoopMs) + " ms", cardX + 14, c2Y + rOff + (rStep * 2), fnt);
    tft.setTextDatum(TL_DATUM);
  };

  renderStats();
  unsigned long lastRefreshMs = millis();
  bool wasTouching = true;
  uint16_t tx, ty;
  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();
    if (millis() - lastRefreshMs >= 2000UL) { lastRefreshMs = millis(); renderStats(); }
    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + backH))
    {
      LcarsAudio::beepLow();
      break;
    }
    wasTouching = touching;
    delay(25);
  }
}

// Displays the Settings QR code portal screen with Info, Wi-Fi, and System Monitor buttons
void openWebPortalScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();
  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 49);
  const int16_t iconBtnW = big ? 76 : 46;
  const int16_t iconGap = big ? 14 : 6;
  const int16_t infoX = big ? 24 : 10;
  const int16_t wifiX = infoX + iconBtnW + iconGap;
  const int16_t graphX = wifiX + iconBtnW + iconGap;
  const int16_t backW = big ? 160 : 94;
  const int16_t backH = big ? 52 : 34;
  const int16_t backX = DISP_W - backW - (big ? 24 : 10);
  const int16_t btnY = footY + (big ? 12 : 6);

  auto drawSettingsQrPage = [&]() {
    drawModernHeader("Settings");
    tft.drawFastHLine(12, footY, DISP_W - 24, 0x3186);

    for (int16_t bx : {infoX, wifiX, graphX})
    {
      tft.fillRoundRect(bx, btnY, iconBtnW, backH, 7, 0x18E3);
      tft.drawRoundRect(bx, btnY, iconBtnW, backH, 7, 0x4B95);
    }
    int16_t icx = infoX + iconBtnW / 2, icy = btnY + backH / 2;
    tft.drawCircle(icx, icy, 9, 0x5E7F);
    tft.fillCircle(icx, icy - 4, 1, TFT_WHITE);
    tft.fillRect(icx - 1, icy - 1, 3, 6, TFT_WHITE);

    int16_t wcx = wifiX + iconBtnW / 2, wcy = btnY + backH / 2 + 6;
    tft.fillCircle(wcx, wcy, 2, TFT_WHITE);
    tft.drawArc(wcx, wcy, 6, 5, 135, 225, TFT_SILVER, 0x18E3);
    tft.drawArc(wcx, wcy, 10, 9, 135, 225, TFT_WHITE, 0x18E3);
    tft.drawArc(wcx, wcy, 14, 13, 135, 225, 0x5E7F, 0x18E3);

    int16_t gcx = graphX + iconBtnW / 2, gcy = btnY + backH / 2;
    tft.drawRoundRect(gcx - 13, gcy - 9, 26, 18, 2, TFT_SILVER);
    tft.fillRect(gcx - 11, gcy - 7, 22, 14, 0x0922);
    tft.drawLine(gcx - 10, gcy + 1, gcx - 6, gcy + 1, 0x2F6B);
    tft.drawLine(gcx - 6, gcy + 1, gcx - 3, gcy - 5, 0x2F6B);
    tft.drawLine(gcx - 3, gcy - 5, gcx + 1, gcy + 5, 0x2F6B);
    tft.drawLine(gcx + 1, gcy + 5, gcx + 4, gcy - 1, 0x2F6B);
    tft.drawLine(gcx + 4, gcy - 1, gcx + 10, gcy - 1, 0x2F6B);

    drawModernButton(backX, btnY, backW, backH, "Back", 0x0A4F, 0x3E7F, TFT_WHITE);

    const int16_t cardX = big ? 24 : 10;
    const int16_t cardY = hdrH + (big ? 16 : 4);
    const int16_t cardW = DISP_W - (cardX * 2);
    const int16_t cardH = footY - cardY - (big ? 16 : 7);
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, 0x18E3);
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, 0x4B95);

    String ipUrl = "http://" + WiFi.localIP().toString();
    String mdnsUrl = "http://" + String(otaHostname) + ".local";
    const int16_t qrBoxSize = big ? 240 : 116;
    const int16_t qrBoxX = cardX + (big ? 24 : 12);
    const int16_t qrBoxY = cardY + ((cardH - qrBoxSize) / 2);
    drawQrCodeCard(qrBoxX, qrBoxY, qrBoxSize, ipUrl);

    int16_t rx = qrBoxX + qrBoxSize + (big ? 28 : 10);
    int16_t maxTxtW = (cardX + cardW) - rx - 12;
    tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, 0x18E3);
    tft.drawString("Scan QR to change", rx, cardY + (big ? 28 : 14), fnt);
    tft.drawString("settings, or browse to:", rx, cardY + (big ? 58 : 31), fnt);
    tft.setTextColor(0x07E0, 0x18E3); tft.drawString(ipUrl, rx, cardY + (big ? 104 : 54), fnt);
    tft.setTextColor(0x5E7F, 0x18E3); tft.drawString(mdnsUrl, rx, cardY + (big ? 138 : 73), fnt);
    tft.setTextColor(TFT_GOLD, 0x18E3); tft.drawString("Must be on Wi-Fi:", rx, cardY + (big ? 196 : 102), fnt);

    String ssidStr = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : String("Not connected");
    while (ssidStr.length() > 8 && tft.textWidth(ssidStr, fnt) > maxTxtW) ssidStr.remove(ssidStr.length() - 1);
    tft.setTextColor(TFT_SILVER, 0x18E3);
    tft.drawString(ssidStr, rx, cardY + (big ? 228 : 119), fnt);
  };

  drawSettingsQrPage();
  bool wasTouching = true;
  uint16_t tx, ty;
  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();
    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && ty >= btnY && ty <= (btnY + backH))
    {
      if (tx >= infoX && tx <= (infoX + iconBtnW)) { LcarsAudio::beepHigh(); openSystemTelemetryScreen(); drawSettingsQrPage(); }
      else if (tx >= wifiX && tx <= (wifiX + iconBtnW)) { LcarsAudio::beepHigh(); openWifiSetupDirect(false); drawSettingsQrPage(); }
      else if (tx >= graphX && tx <= (graphX + iconBtnW)) { LcarsAudio::beepHigh(); showSystemMonitorScreen(); drawSettingsQrPage(); }
      else if (tx >= backX && tx <= (backX + backW)) { LcarsAudio::beepLow(); break; }
    }
    wasTouching = touching;
    delay(25);
  }
}

// Draws the 2x2 main feature tiles and bottom toggles for the in-app Status menu
static void drawInAppSetupLayout()
{
  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t mainStartX = big ? 20 : 7;
  const int16_t mainStartY = hdrH + (big ? 16 : 6);
  const int16_t mainGapX = big ? 16 : 8;
  const int16_t mainGapY = big ? 14 : 6;
  const int16_t mainW = (DISP_W - (mainStartX * 2) - mainGapX) / 2;
  const int16_t mainH = big ? 114 : 56;

  const int16_t togGap = big ? 14 : 6;
  const int16_t botY = mainStartY + (2 * (mainH + mainGapY)) + (big ? 8 : 2);
  const int16_t togH = DISP_H - botY - (big ? 18 : 8);
  const int16_t togW = (DISP_W - (mainStartX * 2) - (togGap * 3)) / 4;
  const int16_t startBtnX = mainStartX + 3 * (togW + togGap);
  const int16_t startBtnW = togW;

  const uint16_t BG_MAIN = 0x0841, TILE_BG = 0x18E3, TILE_BORDER = 0x4B95, TOG_BG = 0x3186, TOG_BORDER = 0x83A0;

  auto mainX = [&](int c) -> int16_t { return mainStartX + c * (mainW + mainGapX); };
  auto mainY = [&](int r) -> int16_t { return mainStartY + r * (mainH + mainGapY); };
  auto togX  = [&](int i) -> int16_t { return mainStartX + i * (togW + togGap); };

  auto drawFrame = [&](int16_t x, int16_t y, int16_t w, int16_t h, uint16_t bg, uint16_t bd) {
    tft.fillRoundRect(x, y, w, h, 8, bg);
    tft.drawRoundRect(x, y, w, h, 8, bd);
  };
  auto drawLbl = [&](int16_t cx, int16_t y, const char *lbl, uint16_t bg, uint16_t col = TFT_WHITE) {
    tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(MC_DATUM);
    tft.setTextColor(col, bg);
    tft.drawString(lbl, cx, y, fnt);
  };

  tft.fillScreen(BG_MAIN);
  tft.fillRoundRect(10, (hdrH - (big ? 26 : 18)) / 2, 5, big ? 26 : 18, 2, 0x3E7F);
  tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, BG_MAIN);
  tft.drawString("Status", 22, hdrH / 2, fnt);
  tft.setTextDatum(MR_DATUM); tft.setTextColor(TFT_SILVER, BG_MAIN);
  String verStr = String(FW_VERSION);
  if (!verStr.startsWith("v")) verStr = "v" + verStr;
  tft.drawString(verStr, DISP_W - 14, hdrH / 2, fnt);
  tft.drawFastHLine(0, hdrH, DISP_W, 0x2965);

  const int16_t iconOffY = big ? 36 : 20;
  const int16_t lblOffY  = big ? 88 : 44;
  const int16_t togLblY  = botY + togH - (big ? 24 : 14);

  // Tile (0,0): Rain
  drawFrame(mainX(0), mainY(0), mainW, mainH, TILE_BG, TILE_BORDER);
  {
    int16_t cx = mainX(0) + mainW / 2, cy = mainY(0) + iconOffY, dcx = gWeatherEnabled ? (cx - 14) : cx;
    uint16_t dropCol = gWeatherEnabled ? 0x5E7F : TFT_DARKGREY, innerCol = gWeatherEnabled ? 0x1A68 : 0x2104;
    tft.fillCircle(dcx, cy + 3, 10, dropCol);
    tft.fillTriangle(dcx - 10, cy + 1, dcx + 10, cy + 1, dcx, cy - 13, dropCol);
    tft.fillCircle(dcx, cy + 3, 6, innerCol);
    tft.fillTriangle(dcx - 6, cy + 1, dcx + 6, cy + 1, dcx, cy - 9, innerCol);
    tft.drawLine(dcx - 5, cy, dcx - 2, cy - 5, gWeatherEnabled ? TFT_WHITE : TFT_SILVER);
    if (gWeatherEnabled)
    {
      tft.setTextDatum(ML_DATUM); tft.setTextColor(TFT_WHITE, TILE_BG);
      tft.drawString(gRainAsPercent ? "%" : "mm", dcx + 15, cy + 1, fnt);
    }
    drawLbl(cx, mainY(0) + lblOffY, "Rain", TILE_BG, gWeatherEnabled ? TFT_WHITE : TFT_SILVER);
  }

  // Tile (1,0): ISS
  drawFrame(mainX(1), mainY(0), mainW, mainH, TILE_BG, TILE_BORDER);
  {
    int16_t cx = mainX(1) + mainW / 2, cy = mainY(0) + iconOffY;
    tft.drawFastHLine(cx - 34, cy, 68, TFT_SILVER);
    for (int16_t wx : {(int16_t)(cx - 33), (int16_t)(cx + 16)})
      for (int16_t wy : {(int16_t)(cy - 12), (int16_t)(cy + 3)})
      {
        tft.fillRect(wx, wy, 17, 9, 0x1B9F); tft.drawRect(wx, wy, 17, 9, 0x7E7F);
      }
    tft.fillRoundRect(cx - 11, cy - 5, 22, 10, 3, TFT_WHITE);
    tft.fillRect(cx - 4, cy - 6, 8, 12, TFT_GOLD);
    drawLbl(cx, mainY(0) + lblOffY, "ISS", TILE_BG);
  }

  // Tile (0,1): Planets
  drawFrame(mainX(0), mainY(1), mainW, mainH, TILE_BG, TILE_BORDER);
  {
    int16_t cx = mainX(0) + mainW / 2, cy = mainY(1) + iconOffY;
    tft.drawEllipse(cx, cy, 28, 7, 0xCE59);
    tft.fillCircle(cx, cy, 11, 0xE580);
    tft.fillCircle(cx - 3, cy - 3, 8, 0xFEA0);
    drawLbl(cx, mainY(1) + lblOffY, "Planets", TILE_BG);
  }

  // Tile (1,1): Settings
  drawFrame(mainX(1), mainY(1), mainW, mainH, TILE_BG, TILE_BORDER);
  {
    int16_t cx = mainX(1) + mainW / 2, cy = mainY(1) + iconOffY;
    for (int a = 0; a < 8; a++)
    {
      float rad = a * 0.785398f;
      tft.fillCircle(cx + (int16_t)roundf(cosf(rad) * 11.5f), cy + (int16_t)roundf(sinf(rad) * 11.5f), 3, TFT_SILVER);
    }
    tft.fillCircle(cx, cy, 9, TFT_SILVER); tft.fillCircle(cx, cy, 4, TILE_BG);
    drawLbl(cx, mainY(1) + lblOffY, "Settings", TILE_BG);
  }

  // Toggle 0: Audio
  drawFrame(togX(0), botY, togW, togH, TOG_BG, TOG_BORDER);
  {
    int16_t cx = togX(0) + togW / 2, cy = gSoundEnabled ? (botY + togH / 2) : (botY + (big ? 44 : 27));
    tft.fillRoundRect(cx - 18, cy - 6, 9, 13, 2, gSoundEnabled ? 0xCE59 : 0x5AEB);
    tft.fillTriangle(cx - 10, cy - 6, cx + 3, cy - 14, cx + 3, cy + 14, gSoundEnabled ? TFT_WHITE : 0x8410);
    if (gSoundEnabled)
    {
      tft.drawArc(cx + 3, cy, 10, 8, 45, 135, 0x5E7F, TOG_BG);
      tft.drawArc(cx + 3, cy, 16, 14, 45, 135, TFT_GOLD, TOG_BG);
    }
    else
    {
      tft.drawLine(cx + 8, cy - 6, cx + 18, cy + 6, 0xF800);
      tft.drawLine(cx + 18, cy - 6, cx + 8, cy + 6, 0xF800);
      drawLbl(cx, togLblY, "Muted", TOG_BG, TFT_SILVER);
    }
  }

  // Toggle 1: Dim
  drawFrame(togX(1), botY, togW, togH, TOG_BG, TOG_BORDER);
  {
    int16_t cx = togX(1) + togW / 2, cy = gDimmerEnabled ? (botY + (big ? 44 : 27)) : (botY + togH / 2);
    tft.fillCircle(cx, cy, 17, gDimmerEnabled ? 0x10A4 : 0x18E3);
    tft.fillCircle(cx - 3, cy + 1, 12, gDimmerEnabled ? 0xFD20 : 0x5AEB);
    tft.fillCircle(cx + 4, cy - 4, 10, gDimmerEnabled ? 0x10A4 : 0x18E3);
    if (gDimmerEnabled) drawLbl(cx, togLblY, "Dim On", TOG_BG, TFT_WHITE);
  }

  // Toggle 2: Mode (Holiday / F1)
  drawFrame(togX(2), botY, togW, togH, TOG_BG, TOG_BORDER);
  {
    int16_t cx = togX(2) + togW / 2, cy = botY + (big ? 44 : 27);
    if (gF1ModeEnabled)
    {
      const uint16_t F1_RED = 0xE8E0;
      tft.fillTriangle(cx - 26, cy + 8, cx - 16, cy - 8, cx - 20, cy + 8, F1_RED);
      tft.fillRect(cx - 14, cy - 8, 25, 5, F1_RED);
      tft.fillRect(cx - 9, cy - 2, 16, 4, F1_RED);
      tft.fillTriangle(cx + 9, cy + 8, cx + 18, cy - 8, cx + 24, cy - 8, F1_RED);
      tft.fillTriangle(cx + 9, cy + 8, cx + 24, cy - 8, cx + 15, cy + 8, F1_RED);
    }
    else
    {
      tft.fillCircle(cx + 11, cy - 9, 5, 0xFEA0);
      tft.fillRect(cx - 21, cy + 10, 42, 3, 0x259A);
      tft.fillEllipse(cx - 2, cy + 11, 17, 3, 0xFEA0);
      tft.drawFastVLine(cx - 3, cy - 5, 15, 0xA280);
      tft.drawLine(cx - 3, cy - 5, cx - 17, cy - 9, 0x2F6B);
      tft.drawLine(cx - 3, cy - 5, cx + 11, cy - 9, 0x2F6B);
    }
    drawLbl(cx, togLblY, "Mode", TOG_BG, TFT_WHITE);
  }

  // Start / Resume Play button
  drawFrame(startBtnX, botY, startBtnW, togH, 0x2D88, 0x5F73);
  int16_t scx = startBtnX + startBtnW / 2, scy = botY + togH / 2;
  tft.fillTriangle(scx - 9, scy - 13, scx - 9, scy + 13, scx + 13, scy, TFT_WHITE);
  tft.setTextDatum(TL_DATUM);
}

// Opens the interactive 2x2 Status & Mode menu
void openInAppSetup()
{
  const bool big = (DISP_W >= 600);
  const int16_t hdrH = big ? 48 : 28;
  const int16_t mainStartX = big ? 20 : 7;
  const int16_t mainStartY = hdrH + (big ? 16 : 6);
  const int16_t mainGapX = big ? 16 : 8;
  const int16_t mainGapY = big ? 14 : 6;
  const int16_t mainW = (DISP_W - (mainStartX * 2) - mainGapX) / 2;
  const int16_t mainH = big ? 114 : 56;
  const int16_t togGap = big ? 14 : 6;
  const int16_t botY = mainStartY + (2 * (mainH + mainGapY)) + (big ? 8 : 2);
  const int16_t togH = DISP_H - botY - (big ? 18 : 8);
  const int16_t togW = (DISP_W - (mainStartX * 2) - (togGap * 3)) / 4;
  const int16_t startBtnX = mainStartX + 3 * (togW + togGap);

  auto mainX = [&](int c) -> int16_t { return mainStartX + c * (mainW + mainGapX); };
  auto mainY = [&](int r) -> int16_t { return mainStartY + r * (mainH + mainGapY); };
  auto togX  = [&](int i) -> int16_t { return mainStartX + i * (togW + togGap); };

  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();
  drawInAppSetupLayout();
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();
    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= mainX(0) && tx <= mainX(0) + mainW && ty >= mainY(0) && ty <= mainY(0) + mainH)
      {
        if (!gWeatherEnabled) { gWeatherEnabled = true; gRainAsPercent = false; }
        else if (!gRainAsPercent) gRainAsPercent = true;
        else gWeatherEnabled = false;
        prefs.begin("display", false);
        prefs.putBool("weather_enabled", gWeatherEnabled);
        prefs.putBool("rain_as_percent", gRainAsPercent);
        prefs.end();
        playBeep(980, 45);
        drawInAppSetupLayout();
      }
      else if (tx >= mainX(1) && tx <= mainX(1) + mainW && ty >= mainY(0) && ty <= mainY(0) + mainH)
      { playBeep(1047, 50); openIssTrackerScreen(); drawInAppSetupLayout(); }
      else if (tx >= mainX(0) && tx <= mainX(0) + mainW && ty >= mainY(1) && ty <= mainY(1) + mainH)
      { playBeep(1047, 50); openPlanetsTrackerScreen(); drawInAppSetupLayout(); }
      else if (tx >= mainX(1) && tx <= mainX(1) + mainW && ty >= mainY(1) && ty <= mainY(1) + mainH)
      { playBeep(880, 50); openWebPortalScreen(); drawInAppSetupLayout(); }
      else if (ty >= botY - 4 && ty <= (botY + togH + 6))
      {
        if (tx >= togX(0) && tx <= togX(0) + togW)
        {
          gSoundEnabled = !gSoundEnabled; LcarsAudio::setEnabled(gSoundEnabled);
          prefs.begin("display", false); prefs.putBool("sound_enabled", gSoundEnabled); prefs.end();
          if (gSoundEnabled) playBeep(1047, 50);
          drawInAppSetupLayout();
        }
        else if (tx >= togX(1) && tx <= togX(1) + togW)
        {
          gDimmerEnabled = !gDimmerEnabled;
          prefs.begin("display", false); prefs.putBool("auto_dim", gDimmerEnabled); prefs.end();
          playBeep(980, 45);
          drawInAppSetupLayout();
        }
        else if (tx >= togX(2) && tx <= togX(2) + togW)
        {
          gF1ModeEnabled = !gF1ModeEnabled;
          prefs.begin("display", false); prefs.putBool("formula1_mode", gF1ModeEnabled); prefs.end();
          playBeep(1047, 50);
          drawInAppSetupLayout();
        }
        else if (tx >= (startBtnX - 4)) { playBeep(1047, 60); break; }
      }
    }
    wasTouching = touching;
    delay(25);
  }

  initSprites();
  if (gF1ModeEnabled) drawF1MainStatic();
  else
  {
    tft.fillScreen(TFT_BLACK);
    drawStaticBackgroundImage();
    displaySSIDAndWhen();
    { int16_t sy = DISP_H - 76; TFT_eSprite bs(&tft); bs.setColorDepth(16); if (bs.createSprite(SCREEN_W, 76) != nullptr) { fillSpriteWithMaldivesSlice(bs, sy, 76); bs.pushSprite(0, sy); } extern void drawWeatherBadge(); drawWeatherBadge(); }
    drawWhere(false);
    if (gWeatherEnabled) { extern void drawWeatherBadge(); drawWeatherBadge(); }
  }
}

#ifdef BOARD_WAVESHARE_43C
extern void openF1HubScreen();
extern void openInAppSetup();
extern void openIssTrackerScreen();
extern void openPlanetsTrackerScreen();
extern bool gF1ModeEnabled;
extern char gWhere[21];
extern char gHomeWhere[21];

static bool gWsDockVisible = true;
static unsigned long gWsDockLastTouchMs = 0;

void wakeWaveshareDock()
{
  gWsDockVisible = true;
  gWsDockLastTouchMs = millis();
}

void drawWaveshareCockpitWidgets(bool isArrived, long diffSecs)
{
  (void)isArrived;
  (void)diffSecs;
  if (DISP_W < 600 || gF1ModeEnabled) return;

  if (gWsDockVisible && gWsDockLastTouchMs > 0 && (millis() - gWsDockLastTouchMs > 6000UL)) {
    gWsDockVisible = false;
  }

  const int16_t rx = 504, rw = 280;

  // Card 1: Destination & Route Overview (purely Holiday)
  tft.fillRoundRect(rx, 54, rw, 120, 14, 0x0882);
  tft.drawRoundRect(rx, 54, rw, 120, 14, 0x0555);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(0x07FF, 0x0882);
  tft.drawString("DESTINATION & ROUTE", rx + 14, 64, 2);

  String destStr = strlen(gWhere) ? String(gWhere) : String("Destination");
  if (destStr.length() > 18) destStr = destStr.substring(0, 18);
  tft.setTextColor(TFT_WHITE, 0x0882);
  tft.drawString(destStr, rx + 14, 88, 4);

  String homeStr = String("From: ") + (strlen(gHomeWhere) ? String(gHomeWhere) : String("Home"));
  if (homeStr.length() > 28) homeStr = homeStr.substring(0, 28);
  tft.setTextColor(0x87F0, 0x0882);
  tft.drawString(homeStr, rx + 14, 124, 2);

  for (int b = 0; b < 8; b++) {
    int bh = 10 + ((b * 5 + 7) % 16);
    tft.fillRoundRect(rx + 14 + b * 32, 164 - bh, 22, bh, 3, (b < 4) ? 0xFFE0 : 0x05BF);
  }

  // Card 2: Mode Switcher Card (Clean toggle between Holiday & Formula 1 modes)
  tft.fillRoundRect(rx, 186, rw, 118, 14, 0x10A3);
  tft.drawRoundRect(rx, 186, rw, 118, 14, 0xF800);
  tft.setTextColor(0xFEA0, 0x10A3);
  tft.drawString("EXPERIENCE MODE", rx + 14, 196, 2);
  tft.setTextColor(TFT_WHITE, 0x10A3);
  tft.drawString("Active: Holiday Countdown", rx + 14, 224, 2);
  tft.fillRoundRect(rx + 14, 254, rw - 28, 38, 10, 0x9000);
  tft.drawRoundRect(rx + 14, 254, rw - 28, 38, 10, 0xF800);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, 0x9000);
  tft.drawString("Switch to Formula 1 Mode", rx + rw / 2, 273, 2);

  if (gWsDockVisible) {
    const int16_t dx = 60, dw = 680, dy = 414, dh = 56;
    tft.fillRoundRect(dx, dy, dw, dh, 20, 0x0861);
    tft.drawRoundRect(dx, dy, dw, dh, 20, 0x07FF);

    const char* labels[5] = { "Holiday", "F1 Mode", "ISS Live", "Sky Radar", "Control" };
    const uint16_t accents[5] = { 0x07FF, 0xF800, 0x07E0, 0xFEA0, 0xAD55 };
    for (int i = 0; i < 5; i++) {
      int16_t bx = dx + 10 + i * 133;
      int16_t bw = 125;
      uint16_t bg = (i == 0) ? 0x0228 : 0x18E3;
      tft.fillRoundRect(bx, dy + 6, bw, dh - 12, 14, bg);
      tft.drawRoundRect(bx, dy + 6, bw, dh - 12, 14, accents[i]);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_WHITE, bg);
      tft.drawString(labels[i], bx + bw / 2, dy + dh / 2, 2);
    }
  } else {
    tft.fillRoundRect(310, 466, 180, 6, 3, 0xBDF7);
  }
}

bool handleWaveshareDockTouch(uint16_t tx, uint16_t ty)
{
  if (DISP_W < 600 || gF1ModeEnabled) return false;

  if (!gWsDockVisible && ty >= 425) {
    wakeWaveshareDock();
    return true;
  }

  // Tapping the Mode Switcher card switches cleanly into Formula 1 mode
  if (tx >= 504 && tx <= 784 && ty >= 186 && ty <= 304) {
    wakeWaveshareDock();
    gF1ModeEnabled = true;
    Preferences p; if (p.begin("holiday", false)) { p.putBool("f1_mode", true); p.end(); }
    return true;
  }

  if (gWsDockVisible && ty >= 410 && tx >= 60 && tx <= 740) {
    wakeWaveshareDock();
    int idx = (tx - 70) / 133;
    if (idx == 1) { gF1ModeEnabled = true; Preferences p; if (p.begin("holiday", false)) { p.putBool("f1_mode", true); p.end(); } return true; }
    if (idx == 2) { openIssTrackerScreen(); return true; }
    if (idx == 3) { openPlanetsTrackerScreen(); return true; }
    if (idx == 4) { openInAppSetup(); return true; }
    return true;
  }

  wakeWaveshareDock();
  return false;
}
#endif

#ifdef BOARD_WAVESHARE_43C
bool gWsTopMenuOpen = false;
extern uint8_t gMasterVolumePct;

extern void playF1StartingLightsSequence();
extern void openPlanetsTrackerScreen();

static void drawDockIcon(int idx, int cx, int cy)
{
  if (idx == 0) { tft.fillCircle(cx, cy, 9, 0xFFE0); tft.drawCircle(cx, cy, 13, 0xFFE0); }
  else if (idx == 1) { tft.drawRect(cx - 13, cy - 5, 7, 10, 0x07E0); tft.drawRect(cx + 6, cy - 5, 7, 10, 0x07E0); tft.fillRect(cx - 4, cy - 4, 8, 8, TFT_WHITE); }
  else if (idx == 2) { tft.fillCircle(cx - 2, cy, 10, 0xFFE0); tft.fillCircle(cx + 4, cy - 3, 8, 0x0842); }
  else if (idx == 3) { tft.fillCircle(cx, cy + 2, 9, 0x07FF); tft.fillTriangle(cx - 9, cy + 2, cx, cy - 11, cx + 9, cy + 2, 0x07FF); }
  else if (idx == 4) { tft.fillRect(cx - 11, cy - 8, 11, 7, 0xF800); tft.fillRect(cx, cy - 8, 11, 7, TFT_WHITE); tft.fillRect(cx - 11, cy - 1, 11, 7, TFT_WHITE); tft.fillRect(cx, cy - 1, 11, 7, 0xF800); }
  else { tft.drawCircle(cx, cy, 8, 0xCE79); tft.drawCircle(cx, cy, 9, 0xCE79); }
}

void drawWaveshareTopAndBottomChrome()
{
  tft.fillRoundRect((DISP_W - 160) / 2, 6, 160, 5, 2, 0xDEDB);

  if (gWsTopMenuOpen)
  {
    int mx = 150, my = 18, mw = 500, mh = 248;
    tft.fillRoundRect(mx, my, mw, mh, 20, 0x0842);
    tft.drawRoundRect(mx, my, mw, mh, 20, 0x055B);
    tft.fillRoundRect((DISP_W - 80) / 2, my + mh - 12, 80, 5, 2, 0x9CD3);
    tft.setTextDatum(TL_DATUM); tft.setTextColor(0xCE79, 0x0842);
    int bPct = (int)(((long)currentBacklightLevel * 100L) / 255L);
    tft.drawString("Brightness  " + String(bPct) + "%", mx + 30, my + 20, 2);
    tft.fillRoundRect(mx + 30, my + 40, mw - 60, 22, 11, 0x18E3);
    tft.fillRoundRect(mx + 30, my + 40, max(22, ((mw - 60) * bPct) / 100), 22, 11, 0x07FF);
    tft.drawString(gMasterVolumePct == 0 ? "Volume  Muted" : ("Volume  " + String(gMasterVolumePct) + "%"), mx + 30, my + 76, 2);
    tft.fillRoundRect(mx + 30, my + 96, mw - 60, 22, 11, 0x18E3);
    tft.fillRoundRect(mx + 30, my + 96, max(22, ((mw - 60) * (int)gMasterVolumePct) / 100), 22, 11, gMasterVolumePct == 0 ? 0x52AA : 0x07E0);
    int bw = (mw - 76) / 2;
    const char *bLabels[2] = {"Settings & QR", "Dim Screen"};
    for (int i = 0; i < 2; i++) {
      int bx = mx + 30 + i * (bw + 16);
      tft.fillRoundRect(bx, my + 140, bw, 76, 14, 0x18E3);
      tft.drawRoundRect(bx, my + 140, bw, 76, 14, 0x4A69);
      tft.setTextDatum(MC_DATUM); tft.setTextColor(TFT_WHITE, 0x18E3);
      tft.drawString(bLabels[i], bx + bw / 2, my + 178, 4);
    }
    return;
  }
  if (gWsDockVisible && (millis() - gWsDockLastTouchMs > 5500UL)) gWsDockVisible = false;
  if (!gWsDockVisible)
  {
    tft.fillRoundRect((DISP_W - 160) / 2, DISP_H - 12, 160, 5, 2, 0xDEDB);
    return;
  }

  int dw = 576, dx = (DISP_W - dw) / 2, dy = DISP_H - 78, dh = 70;
  tft.fillRoundRect(dx, dy, dw, dh, 20, 0x0842);
  tft.drawRoundRect(dx, dy, dw, dh, 20, 0x4A69);
  const char *dLabels[6] = {"Holiday", "ISS", "Sky", "Rain", "Formula 1", "Settings"};
  for (int i = 0; i < 6; i++)
  {
    int ix = dx + 12 + i * 92;
    bool active = (i == 0 && !gF1ModeEnabled) || (i == 4 && gF1ModeEnabled);
    if (active) tft.fillRoundRect(ix, dy + 5, 86, 60, 14, 0x18E3);
    drawDockIcon(i, ix + 43, dy + 26);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(active ? TFT_WHITE : 0xCE79, active ? 0x18E3 : 0x0842);
    tft.drawString(dLabels[i], ix + 43, dy + 54, 2);
  }
}

bool handleWaveshareTopAndDockTouch(uint16_t tx, uint16_t ty)
{
  gWsDockLastTouchMs = millis();
  if (gWsTopMenuOpen) {
    int mx = 150, my = 18, mw = 500, mh = 248;
    if (tx >= mx && tx <= mx + mw && ty >= my && ty <= my + mh) {
      if (ty >= my + 32 && ty <= my + 70 && tx >= mx + 30 && tx <= mx + mw - 30) {
        int pct = constrain(((int)tx - (mx + 30)) * 100 / (mw - 60), 10, 100);
        currentBacklightLevel = (uint8_t)((pct * 255) / 100); ws43cSetBacklight(true);
      } else if (ty >= my + 88 && ty <= my + 126 && tx >= mx + 30 && tx <= mx + mw - 30) {
        int pct = ((int)tx - (mx + 30)) * 100 / (mw - 60);
        gMasterVolumePct = (pct < 8) ? 0 : (uint8_t)constrain(pct, 0, 100);
      } else if (ty >= my + 136 && ty <= my + 220) {
        int bw = (mw - 76) / 2, col = ((int)tx - (mx + 30)) / (bw + 16);
        gWsTopMenuOpen = false;
        if (col == 0) openWebPortalScreen();
        else if (col == 1) { inDimClockMode = true; updateAutoBacklight(true); }
      }
      return true;
    }
    gWsTopMenuOpen = false; return true;
  }
  if (ty <= 30 && tx >= 270 && tx <= 530) { gWsTopMenuOpen = true; return true; }
  if (!gWsDockVisible && ty >= DISP_H - 36) { gWsDockVisible = true; return true; }
  int dw = 576, dx = (DISP_W - dw) / 2, dy = DISP_H - 78;
  if (gWsDockVisible && ty >= dy && tx >= dx && tx <= dx + dw) {
    int idx = ((int)tx - (dx + 12)) / 92;
    if (idx == 0) { gF1ModeEnabled = false; Preferences p; if (p.begin("holiday", false)) { p.putBool("f1_mode", false); p.end(); } }
    else if (idx == 1) openIssTrackerScreen();
    else if (idx == 2) openPlanetsTrackerScreen();
    else if (idx == 4) { gF1ModeEnabled = true; Preferences p; if (p.begin("holiday", false)) { p.putBool("f1_mode", true); p.end(); } }
    else if (idx == 5) openWebPortalScreen();
    return true;
  }
  return false;
}
#endif
#ifdef BOARD_WAVESHARE_43C
void drawWaveshareHomeButton()
{
  tft.fillRoundRect(16, 12, 110, 38, 10, 0x1824);
  tft.drawRoundRect(16, 12, 110, 38, 10, TFT_CYAN);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, 0x1824);
  tft.drawString("< Home", 71, 31, 2);
}
#endif