#include "touch_backlight.h"
#include "ui_widgets.h"
#include "gpiopins.h"
#include <SPI.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <Preferences.h>
#include <WebServer.h>

extern TFT_eSPI tft;
extern Preferences prefs;
extern WebServer otaServer;
extern bool gDimmerEnabled;
extern bool gF1ModeEnabled;
extern bool gWeatherEnabled;
extern bool isWeatherPopupOpen;
extern bool isForecastPillVisible;
extern bool isClockModePillVisible;
extern void playBeep(uint16_t freq, uint16_t durMs);
extern void displaySSIDAndWhen();
extern void drawStaticBackgroundImage();
extern void drawWhere(bool isArrived);
extern void drawWeatherBadge();
extern void drawF1MainStatic();
extern void drawF1SplashScreen();
extern bool hasF1ScheduleLoaded();

XPT2046_Touchscreen touch(AZTOUCH_TOUCH_CS);

int16_t gTouchMinX = 370, gTouchMaxX = 3700, gTouchMinY = 3600, gTouchMaxY = 470;
bool gHasCornerCal = false;
int16_t gCalTLX = 3700, gCalTLY = 3600, gCalTRX = 370, gCalTRY = 3600;
int16_t gCalBRX = 370, gCalBRY = 470, gCalBLX = 3700, gCalBLY = 470;

int16_t gLastTouchX = -1, gLastTouchY = -1, gLastTouchZ = 0;
volatile bool gVirtualTapPending = false;
volatile uint16_t gVirtualTapX = 0, gVirtualTapY = 0;

constexpr uint8_t BL_PWM_CHANNEL = 6;
constexpr uint8_t BL_BRIGHT_DAY = 0;
constexpr uint8_t BL_BRIGHT_NIGHT = 170;
uint8_t currentBacklightLevel = BL_BRIGHT_DAY;
bool inDimClockMode = false;
unsigned long lastBacklightBoostMs = 0;

// Initializes XPT2046 SPI touchscreen
void initTouchscreen()
{
#ifndef BOARD_WAVESHARE_43C
  pinMode(AZTOUCH_TOUCH_CS, OUTPUT);
  digitalWrite(AZTOUCH_TOUCH_CS, HIGH);
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI);
  touch.begin();
  touch.setRotation(1);
#endif
}

// Reads a calibrated touch coordinate (supports virtual taps and 4-corner bilinear mapping)
bool getTouchPixel(uint16_t &x, uint16_t &y)
{
  if (gVirtualTapPending)
  {
    gVirtualTapPending = false;
    x = constrain(gVirtualTapX, (uint16_t)0, (uint16_t)319);
    y = constrain(gVirtualTapY, (uint16_t)0, (uint16_t)239);
    gLastTouchX = x; gLastTouchY = y; gLastTouchZ = 1000;
    return true;
  }
  if (!touch.touched()) return false;
  TS_Point p = touch.getPoint();
  if (p.z <= 250) return false;

  long px = 0, py = 0;
  if (gHasCornerCal)
  {
    float avgTopY = 0.5f * (float)(gCalTLY + gCalTRY);
    float avgBotY = 0.5f * (float)(gCalBLY + gCalBRY);
    float vFrac = (fabsf(avgBotY - avgTopY) > 100.0f) ? constrain(((float)p.y - avgTopY) / (avgBotY - avgTopY), 0.0f, 1.0f) : 0.0f;
    float leftX = (float)gCalTLX + vFrac * (float)(gCalBLX - gCalTLX);
    float rightX = (float)gCalTRX + vFrac * (float)(gCalBRX - gCalTRX);
    float uFrac = (fabsf(rightX - leftX) > 100.0f) ? constrain(((float)p.x - leftX) / (rightX - leftX), 0.0f, 1.0f) : 0.0f;
    float topY = (float)gCalTLY + uFrac * (float)(gCalTRY - gCalTLY);
    float botY = (float)gCalBLY + uFrac * (float)(gCalBRY - gCalBLY);
    if (fabsf(botY - topY) > 100.0f) vFrac = constrain(((float)p.y - topY) / (botY - topY), 0.0f, 1.0f);
    px = (long)roundf(uFrac * 319.0f);
    py = (long)roundf(vFrac * 239.0f);
  }
  else
  {
    px = map((long)p.x, gTouchMinX, gTouchMaxX, 320, 0);
    py = map((long)p.y, gTouchMinY, gTouchMaxY, 240, 0);
  }
  x = (uint16_t)constrain(px, 0L, 319L);
  y = (uint16_t)constrain(py, 0L, 239L);
  gLastTouchX = x; gLastTouchY = y; gLastTouchZ = p.z;
  return true;
}

// Displays feedback banner when startup calibration is queued
void notifyStartupCalibrationQueued()
{
  playBeep(1047, 60);
  tft.fillRect(10, 196, 300, 36, UI_BG);
  tft.setFreeFont(nullptr); tft.setTextFont(2); tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_ACCENT, UI_BG);
  tft.drawString("Touch calibration queued...", 160, 214, 2);
  tft.setTextDatum(TL_DATUM);
}

// Runs interactive 4-corner crosshair touch calibration and saves to NVS
void runTouchCalibration()
{
  const int16_t margin = 24;
  const int16_t targets[4][2] = {{24, 24}, {295, 24}, {295, 215}, {24, 215}};
  long rawX[4] = {}, rawY[4] = {};

  unsigned long liftWait = millis();
  while (touch.touched() && (millis() - liftWait < 2000UL)) { otaServer.handleClient(); delay(20); }

  for (int step = 0; step < 4; step++)
  {
    drawModernHeader("Touch Calibration", (String(step + 1) + " / 4").c_str());
    tft.fillRoundRect(46, 86, 228, 68, 8, UI_CARD);
    tft.drawRoundRect(46, 86, 228, 68, 8, UI_BORDER);
    tft.setFreeFont(nullptr); tft.setTextFont(2); tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("Tap center of crosshair", 160, 108, 2);
    tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
    tft.drawString("Use fingernail or stylus", 160, 130, 2);
    tft.setTextDatum(TL_DATUM);

    int16_t cx = targets[step][0], cy = targets[step][1];
    auto drawCross = [&](uint16_t col) {
      tft.drawCircle(cx, cy, 13, col); tft.drawCircle(cx, cy, 7, col);
      tft.drawFastHLine(cx - 17, cy, 35, col); tft.drawFastVLine(cx, cy - 17, 35, col);
      tft.fillCircle(cx, cy, 3, TFT_WHITE);
    };
    drawCross(UI_ACCENT);

    bool captured = false;
    while (!captured)
    {
      otaServer.handleClient();
      if (touch.touched() && touch.getPoint().z > 250)
      {
        long sx = 0, sy = 0; int cnt = 0;
        for (int s = 0; s < 10; s++)
        {
          if (touch.touched()) { TS_Point sp = touch.getPoint(); if (sp.z > 250) { sx += sp.x; sy += sp.y; cnt++; } }
          delay(12);
        }
        if (cnt >= 4) { rawX[step] = sx / cnt; rawY[step] = sy / cnt; captured = true; drawCross(UI_SUCCESS); playBeep(1047, 55); }
      }
      delay(15);
    }
    while (touch.touched()) { otaServer.handleClient(); delay(20); }
    delay(180);
  }

  float spanX = 271.0f, spanY = 191.0f;
  gCalTLX = (int16_t)roundf(rawX[0] + ((rawX[0] - rawX[1]) / spanX) * margin);
  gCalTRX = (int16_t)roundf(rawX[1] - ((rawX[0] - rawX[1]) / spanX) * margin);
  gCalBRX = (int16_t)roundf(rawX[2] - ((rawX[3] - rawX[2]) / spanX) * margin);
  gCalBLX = (int16_t)roundf(rawX[3] + ((rawX[3] - rawX[2]) / spanX) * margin);
  gCalTLY = (int16_t)roundf(rawY[0] - ((rawY[3] - rawY[0]) / spanY) * margin);
  gCalTRY = (int16_t)roundf(rawY[1] - ((rawY[2] - rawY[1]) / spanY) * margin);
  gCalBRY = (int16_t)roundf(rawY[2] + ((rawY[2] - rawY[1]) / spanY) * margin);
  gCalBLY = (int16_t)roundf(rawY[3] + ((rawY[3] - rawY[0]) / spanY) * margin);
  gHasCornerCal = true;

  prefs.begin("touch", false);
  prefs.putInt("tl_x", gCalTLX); prefs.putInt("tl_y", gCalTLY);
  prefs.putInt("tr_x", gCalTRX); prefs.putInt("tr_y", gCalTRY);
  prefs.putInt("br_x", gCalBRX); prefs.putInt("br_y", gCalBRY);
  prefs.putInt("bl_x", gCalBLX); prefs.putInt("bl_y", gCalBLY);
  prefs.end();
  playBeep(1319, 90);
}

// Writes PWM brightness on AZ-Touch or updates state on Waveshare S3
static void applyBacklightDuty(uint8_t level)
{
  currentBacklightLevel = level;
#ifndef BOARD_WAVESHARE_43C
  ledcWrite(BL_PWM_CHANNEL, level);
#endif
}

// Initializes 5 kHz active-LOW PWM backlight on GPIO 15
void initBacklightPWM()
{
#ifndef BOARD_WAVESHARE_43C
  ledcSetup(BL_PWM_CHANNEL, 5000, 8);
  ledcAttachPin(AZTOUCH_BL_PIN, BL_PWM_CHANNEL);
#endif
  applyBacklightDuty(BL_BRIGHT_DAY);
}

// Restores full UI when waking from dim night clock mode
void wakeFromDimClockMode(bool isArrived)
{
  if (!inDimClockMode) return;
  inDimClockMode = false;
  if (gF1ModeEnabled) { hasF1ScheduleLoaded() ? drawF1MainStatic() : drawF1SplashScreen(); return; }
  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  if (gWeatherEnabled) drawWeatherBadge();
}

// Manages automatic backlight fade and transition to dim clock mode
void updateAutoBacklight(bool isArrived)
{
  if (!gDimmerEnabled)
  {
    if (inDimClockMode) wakeFromDimClockMode(isArrived);
    if (currentBacklightLevel != BL_BRIGHT_DAY) applyBacklightDuty(BL_BRIGHT_DAY);
    return;
  }
  unsigned long sinceTouch = millis() - lastBacklightBoostMs;
  if (sinceTouch < 15000UL)
  {
    if (inDimClockMode) wakeFromDimClockMode(isArrived);
    if (currentBacklightLevel != BL_BRIGHT_DAY) applyBacklightDuty(BL_BRIGHT_DAY);
  }
  else if (sinceTouch < 45000UL)
  {
    if (inDimClockMode) wakeFromDimClockMode(isArrived);
    uint8_t target = (uint8_t)(((uint32_t)BL_BRIGHT_NIGHT * (sinceTouch - 15000UL)) / 30000UL);
    if (abs((int)target - (int)currentBacklightLevel) >= 2) applyBacklightDuty(target);
  }
  else
  {
    if (currentBacklightLevel != BL_BRIGHT_NIGHT) applyBacklightDuty(BL_BRIGHT_NIGHT);
    if (!inDimClockMode && !isWeatherPopupOpen && sinceTouch >= 390000UL)
    {
      inDimClockMode = true; isClockModePillVisible = false; isForecastPillVisible = false;
      tft.fillScreen(TFT_BLACK);
    }
  }
}
