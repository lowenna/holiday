#include <WiFiManager.h>
#include <WiFiMulti.h>
#include <esp_wifi.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <nvs.h>
#include <WebServer.h>
#include <Update.h>
#include <ESPmDNS.h>
//#include <ArduinoOTA.h>
#include <time.h>
#include <SPI.h>
#include <TFT_eSPI.h>
#include <TJpg_Decoder.h>
#include <XPT2046_Touchscreen.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <sys/time.h>
#include "audio.h"
#include "iss.h"
#include "planets.h"
#include "maldives.h" // Hexdump of 320x240 JPG background
#include "NotoSansBold36.h"
#include "NotoSansBold48Digits.h"
#include "fw_version.h"
#include "ota_updater.h"
#include <qrcode.h>
#include <vector>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>
#include "otawebpage.h"
#include "f1.h"
#include "ui_widgets.h"
#include "nvs_config.h"
#include "touch_backlight.h"
#include "web_portal.h"
extern bool gHasValidFlashBg;
extern uint16_t gClockColor565;
extern bool gClockColorIsBright;
long getEffectiveDestOffsetSec();
#include "gpiopins.h"

SET_LOOP_TASK_STACK_SIZE(16384);


WebServer otaServer(80);

extern void drawWeatherBadge();                                   // weather.cpp
extern void fetchDestinationWeather();                            // weather.cpp
extern void startBackgroundWeatherFetch();
extern volatile bool weatherFetchInProgress;
extern volatile bool weatherReadyToDraw;
extern bool handleWeatherForecastTouch(uint16_t tx, uint16_t ty); // weather.cpp
extern void closeWeatherDetailPopup(bool isArrived);              // weather.cpp
extern bool isWeatherPopupOpen;                                   // weather.cpp
extern bool isForecastPillVisible;                                // weather.cpp
extern unsigned long forecastPillShownMs;                         // weather.cpp
extern constexpr unsigned long FORECAST_PILL_MS = 2500UL;         // weather.cpp
extern void hideForecastPill();                                   // weather.cpp
extern unsigned long weatherPopupOpenedMs;                        // weather.cpp
extern float cachedLat;                                           // weather.cpp
extern float cachedLon;                                           // weather.cpp
extern bool hasMarineData;                                        // weather.cpp
extern String weatherTempStr;                                     // weather.cpp
extern String weatherCondStr;                                     // weather.cpp
extern bool hasCachedCoords;                                      // weather.cpp
extern bool weatherGeoFailed;
extern bool hasHomeCoords;
extern bool homeGeoFailed;
extern long destUtcOffsetSec;                                     // weather.cpp
extern bool hasDestUtcOffset;                                     // weather.cpp

extern int gSelectedF1Round;
extern time_t getSelectedF1TargetEpoch(time_t nowUtc);
extern bool stepSelectedF1Round(int delta);

// 0 = Time Left (DD.HH:MM:SS), 1 = Destination Local Time (HH:MM:SS), 2 = UK Local Time (HH:MM:SS)
int countdownClockMode = 0;
void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH);
void drawWifiSignalBars(int x, int y);


// AZ-Touch MOD V01-03, 2.8" display default calibration values (overridden by NVS if calibrated)
constexpr int16_t DEFAULT_TOUCH_MIN_X = 370;
constexpr int16_t DEFAULT_TOUCH_MIN_Y = 3600;
constexpr int16_t DEFAULT_TOUCH_MAX_X = 3700;
constexpr int16_t DEFAULT_TOUCH_MAX_Y = 470;
constexpr int16_t TOUCH_MIN_Z = 250;

int16_t gTouchMinX = DEFAULT_TOUCH_MIN_X;
int16_t gTouchMaxX = DEFAULT_TOUCH_MAX_X;
int16_t gTouchMinY = DEFAULT_TOUCH_MIN_Y;
int16_t gTouchMaxY = DEFAULT_TOUCH_MAX_Y;

// 4-corner bilinear touch calibration bounds (at screen corners (0,0), (319,0), (319,239), (0,239))
bool gHasCornerCal = false;
int16_t gCalTLX = DEFAULT_TOUCH_MAX_X, gCalTLY = DEFAULT_TOUCH_MIN_Y;
int16_t gCalTRX = DEFAULT_TOUCH_MIN_X, gCalTRY = DEFAULT_TOUCH_MIN_Y;
int16_t gCalBRX = DEFAULT_TOUCH_MIN_X, gCalBRY = DEFAULT_TOUCH_MAX_Y;
int16_t gCalBLX = DEFAULT_TOUCH_MAX_X, gCalBLY = DEFAULT_TOUCH_MAX_Y;

// Screen layout coordinates (320x240 landscape)
constexpr int16_t SCREEN_W = 320;
constexpr int16_t SCREEN_H = 240;
constexpr int16_t TOP_BAR_H = 24; // Top bar overlay area (y = 0..23)
constexpr int16_t BG_IMAGE_Y = 0;          // Draw background starting at top edge (y = 0)
constexpr int16_t BG_IMAGE_MAX_H = 240;  // Allow full 240px screen height
constexpr int16_t COUNTDOWN_Y = 169;
constexpr int16_t COUNTDOWN_H = 48;
constexpr int16_t BOT_LINE_Y = 216;
constexpr int16_t BOT_TEXT_Y = 216; // Bottom bar overlay area (y = 216..239)

extern int16_t WHERE_Y;
extern unsigned long WEATHER_INTERVAL_MS;
extern unsigned long lastWeatherFetchMs;

unsigned long lastInteractionMillis = 0;


// NTP Timezone (UK GMT/BST) & OTA Hostname
const char *MY_TZ = "GMT0BST,M3.5.0/1,M10.5.0";

// ============================================================================
// Unified Modern UI Design System (Settings, Web Info & Wi-Fi Portal)
// ============================================================================


// ============================================================================
// Global Objects & State
// ============================================================================
//XPT2046_Touchscreen touch(AZTOUCH_TOUCH_CS, AZTOUCH_TOUCH_IRQ);
XPT2046_Touchscreen touch(AZTOUCH_TOUCH_CS);

TFT_eSPI tft = TFT_eSPI();
// WebServer otaServer(80);

// Persistent sprites to avoid heap fragmentation and repeated JPG decoding
TFT_eSprite topTimeSprite(&tft);
//TFT_eSprite countdownBgSprite(&tft);
TFT_eSprite countdownFgSprite(&tft);

Preferences prefs;
bool holidayCelebrated = false;
bool touchWasDown = false;

// Default holiday configuration (overwritten by NVS if saved)
char gHour[3] = "10";
char gMins[3] = "00";
char gDay[3] = "05";
char gMonth[3] = "12";
char gYear[5] = "2026";
char gWhere[21] = "Horubadhoo";
char gHomeWhere[21] = "Croydon";
bool gSoundEnabled = true;

void playBeep(uint16_t freq, uint16_t durMs)
{
  if (gSoundEnabled)
  {
    tone(AZTOUCH_BEEPER, freq, durMs);
  }
}

bool gWeatherEnabled = true;
bool gDimmerEnabled = true;
bool gIslandPlusOne = false;
bool gRainAsPercent = false;
bool gUsedHttpTimeFallback = false;

time_t rawhol = 0;

// ============================================================================
// Error & Status Reporting
// ============================================================================
// Forward declarations for functions defined later in this file
extern char gBgSetting[48];
extern uint8_t *gCustomBgBuf;
extern size_t gCustomBgLen;
// ============================================================================
// Live Hardware & Dual-Core CPU Telemetry
// ============================================================================
volatile uint32_t gIdleCountCore0 = 0;
volatile uint32_t gIdleCountCore1 = 0;
uint8_t gCpu0LoadPct = 0;
uint8_t gCpu1LoadPct = 0;
uint32_t gLoopCount = 0;
uint32_t gLoopHz = 0;
uint32_t gMaxLoopMs = 0;
uint32_t gTotalTaps = 0;
int16_t gLastTouchX = -1;
int16_t gLastTouchY = -1;
int16_t gLastTouchZ = 0;

void idleTaskCore0(void *pvParameters)
{
  (void)pvParameters;
  for (;;)
  {
    gIdleCountCore0++;
    if ((gIdleCountCore0 & 0x3FFF) == 0)
    {
      vTaskDelay(1);
    }
  }
}

void idleTaskCore1(void *pvParameters)
{
  (void)pvParameters;
  for (;;)
  {
    gIdleCountCore1++;
    if ((gIdleCountCore1 & 0x3FFF) == 0)
    {
      vTaskDelay(1);
    }
  }
}

void initCpuTelemetry()
{
  xTaskCreatePinnedToCore(idleTaskCore0, "idleMon0", 1024, nullptr, tskIDLE_PRIORITY, nullptr, 0);
  xTaskCreatePinnedToCore(idleTaskCore1, "idleMon1", 1024, nullptr, tskIDLE_PRIORITY, nullptr, 1);
}

void updateTelemetry()
{
  static unsigned long lastSampleMs = 0;
  static uint32_t lastIdle0 = 0;
  static uint32_t lastIdle1 = 0;
  static uint32_t maxIdleRate0 = 1000;
  static uint32_t maxIdleRate1 = 1000;

  unsigned long now = millis();
  if (lastSampleMs == 0)
  {
    lastSampleMs = now;
    lastIdle0 = gIdleCountCore0;
    lastIdle1 = gIdleCountCore1;
    return;
  }

  unsigned long dt = now - lastSampleMs;
  if (dt < 500UL)
    return;

  uint32_t curIdle0 = gIdleCountCore0;
  uint32_t curIdle1 = gIdleCountCore1;

  uint32_t rate0 = (uint32_t)(((curIdle0 - lastIdle0) * 1000ULL) / dt);
  uint32_t rate1 = (uint32_t)(((curIdle1 - lastIdle1) * 1000ULL) / dt);

  if (rate0 > maxIdleRate0)
    maxIdleRate0 = rate0;
  if (rate1 > maxIdleRate1)
    maxIdleRate1 = rate1;

  int load0 = 100 - (int)((rate0 * 100UL) / maxIdleRate0);
  int load1 = 100 - (int)((rate1 * 100UL) / maxIdleRate1);
  gCpu0LoadPct = (uint8_t)constrain(load0, 0, 100);
  gCpu1LoadPct = (uint8_t)constrain(load1, 0, 100);

  gLoopHz = (uint32_t)((gLoopCount * 1000ULL) / dt);
  gLoopCount = 0;

  lastIdle0 = curIdle0;
  lastIdle1 = curIdle1;
  lastSampleMs = now;
}


uint8_t &gCpuLoad0Pct = gCpu0LoadPct;
uint8_t &gCpuLoad1Pct = gCpu1LoadPct;
uint32_t &gLoopsPerSec = gLoopHz;
uint32_t &gPeakLoopMs = gMaxLoopMs;
uint32_t &gTotalTouchTaps = gTotalTaps;

void updateCpuAndLoopStats(uint32_t localLoops, uint32_t localPeakMs)
{
  gLoopCount += localLoops;
  if (localPeakMs > gMaxLoopMs)
  {
    gMaxLoopMs = localPeakMs;
  }
  updateTelemetry();
}

// ============================================================================
// Custom & GitHub Background Image Storage (Direct LittleFS Stream — 0 KB RAM)
// ============================================================================
bool tftOutputMainBg(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= BG_IMAGE_MAX_H)
    return false;
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}



// Returns destination UTC offset in seconds including optional +1h resort offset
long getEffectiveDestOffsetSec()
{
  return destUtcOffsetSec + (gIslandPlusOne ? 3600L : 0L);
}

void drawStaticBackgroundImage()
{
  TJpgDec.setCallback(tftOutputMainBg);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg"))
  {
    TJpgDec.drawFsJpg(0, BG_IMAGE_Y, "/bg.jpg", LittleFS);
  }
  else
  {
    TJpgDec.drawJpg(0, BG_IMAGE_Y, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
  }
}

static TFT_eSprite *gSliceSpritePtr = nullptr;
static int16_t gSliceMaxH = 0;

bool tftOutputBgSlice(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= gSliceMaxH || gSliceSpritePtr == nullptr)
    return false;
  gSliceSpritePtr->pushImage(x, y, w, h, bitmap);
  return true;
}

void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH)
{
  spr.setSwapBytes(true);
  spr.fillSprite(TFT_BLACK);
  gSliceSpritePtr = &spr;
  gSliceMaxH = sliceH;
  TJpgDec.setCallback(tftOutputBgSlice);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg"))
  {
    TJpgDec.drawFsJpg(0, BG_IMAGE_Y - screenY, "/bg.jpg", LittleFS);
  }
  else
  {
    TJpgDec.drawJpg(0, BG_IMAGE_Y - screenY, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
  }
  gSliceSpritePtr = nullptr;
}



volatile bool gSettingsUpdatedRedraw = false;

// ============================================================================
// Touch, Audio & Display Helpers
// ============================================================================

void playHolidayFanfare()
{
  if (!gSoundEnabled)
    return;

  LcarsAudio::beepBoot();
  unsigned long start = millis();
  while (millis() - start < 450)
  {
    LcarsAudio::update();
  }

  const int notes[] = {523, 659, 784, 1047};
  const int durations[] = {140, 140, 140, 420};
  for (int i = 0; i < 4; i++)
  {
    tone(AZTOUCH_BEEPER, notes[i], durations[i]);
    delay(durations[i] + 40);
  }
  noTone(AZTOUCH_BEEPER);
}


void drawSettingsGearIcon(TFT_eSprite &spr, int cx, int cy, uint16_t col)
{
  uint16_t centerBg = spr.readPixel(cx, cy);

  // 1. Draw 8 crisp radial teeth around the outer perimeter
  for (int i = 0; i < 8; i++)
  {
    float rad = (i * 45.0f) * 0.0174533f;
    int tx = cx + (int)roundf(cosf(rad) * 7.2f);
    int ty = cy + (int)roundf(sinf(rad) * 7.2f);
    spr.fillRoundRect(tx - 1, ty - 1, 3, 3, 1, col);
  }

  // 2. Main gear wheel body & metallic inner bevel
  spr.fillCircle(cx, cy, 6, col);
  spr.drawCircle(cx, cy, 5, 0x4208);

  // 3. Hollow centre axle hole showing the translucent sky behind it
  spr.fillCircle(cx, cy, 2, centerBg);
  spr.drawCircle(cx, cy, 3, 0x7BEF);
}
void displayCurrentTimeSprite(time_t rawLocal)
{
  extern portMUX_TYPE gWeatherMux;

  // 1. Decode the top 24px slice of the active background
  fillSpriteWithMaldivesSlice(topTimeSprite, 0, TOP_BAR_H);

  // 2. Sample average luminance across the top bar
  uint32_t lumSum = 0;
  uint32_t samples = 0;
  for (int16_t y = 2; y < TOP_BAR_H - 2; y += 3)
  {
    for (int16_t x = 4; x < SCREEN_W - 4; x += 8)
    {
      uint16_t p = topTimeSprite.readPixel(x, y);
      uint8_t r = ((p >> 11) & 0x1F) << 3;
      uint8_t g = ((p >> 5) & 0x3F) << 2;
      uint8_t b = (p & 0x1F) << 3;
      lumSum += (r * 77 + g * 150 + b * 29) >> 8;
      samples++;
    }
  }
  uint8_t avgLum = (samples > 0) ? (uint8_t)(lumSum / samples) : 128;

  // Stronger frosted dark-navy scrim (alpha 145..195) matching the weather cards
  uint8_t rowAlpha = (uint8_t)constrain(map((int)avgLum, 30, 210, 145, 195), 145, 195);
  const uint16_t scrimCol = 0x0008; // Deep navy-black

  for (int16_t y = 0; y < TOP_BAR_H - 1; y++)
  {
    for (int16_t x = 0; x < SCREEN_W; x++)
    {
      uint16_t bgPix = topTimeSprite.readPixel(x, y);
      topTimeSprite.drawPixel(x, y, tft.alphaBlend(rowAlpha, scrimCol, bgPix));
    }
  }
  // Crisp subtle cyan hairline at the bottom edge (y = 23) to separate bar from photo
  for (int16_t x = 0; x < SCREEN_W; x++)
  {
    uint16_t bgPix = topTimeSprite.readPixel(x, TOP_BAR_H - 1);
    topTimeSprite.drawPixel(x, TOP_BAR_H - 1, tft.alphaBlend(135, TFT_DARKCYAN, bgPix));
  }

  const int16_t midY = TOP_BAR_H / 2;
  drawWifiSignalBars(5, midY - 7);

  topTimeSprite.setFreeFont(nullptr);
  topTimeSprite.setTextFont(2);
  topTimeSprite.setTextSize(1);
  topTimeSprite.setTextDatum(ML_DATUM);

  // Helper: full 8-direction dark halo + bright foreground text
    auto drawOutlinedText = [&](const String &txt, int16_t tx, int16_t ty, uint16_t fgCol) {
    topTimeSprite.setTextColor(0x0008);
    topTimeSprite.drawString(txt, tx + 1, ty + 1, 2);
    topTimeSprite.setTextColor(fgCol);
    topTimeSprite.drawString(txt, tx, ty, 2);
  };

  int x = 27;
  const int maxTextX = SCREEN_W - 26;

  if (gF1ModeEnabled)
  {
    F1SessionInfo nextSess = {};
    String gpTitle, locName;
    int rnd = 0, ssn = 2026;
    String f1Bar = "Formula 1";
    if (getNextF1Session(nextSess, gpTitle, locName, rnd, ssn))
    {
      f1Bar = "R" + String(rnd) + ": " + gpTitle + " | " + String(nextSess.shortName);
    }
    while (f1Bar.length() > 0 && (x + topTimeSprite.textWidth(f1Bar, 2)) > maxTextX)
    {
      f1Bar.remove(f1Bar.length() - 1);
    }
    drawOutlinedText(f1Bar, x, midY, TFT_GOLD);
  }
  else
  {
    // 1. If arrived, show "Day N" first
    if (rawLocal > 1700000000L && rawhol > 0)
    {
      double elapsedSecs = difftime(rawLocal, rawhol);
      if (elapsedSecs >= 0)
      {
        int holidayDayNum = ((int)elapsedSecs / 86400) + 1;
        String dayLabel = "Day " + String(holidayDayNum);
        drawOutlinedText(dayLabel, x, midY, TFT_GOLD);
        x += topTimeSprite.textWidth(dayLabel, 2) + 8;
      }
    }

    String snapTemp;
    String snapCond;
    taskENTER_CRITICAL(&gWeatherMux);
    snapTemp = weatherTempStr;
    snapCond = weatherCondStr;
    taskEXIT_CRITICAL(&gWeatherMux);

    // 2. Warn immediately if Home or Destination geocoding failed
    if ((weatherGeoFailed || homeGeoFailed) && x < maxTextX)
    {
      String errLbl = weatherGeoFailed ? "Destination not found" : "Home not found";
      drawOutlinedText(errLbl, x, midY, TFT_ORANGE);
    }
    // 3. Otherwise show clean "28°C Clear" weather summary
    else if (gWeatherEnabled && snapTemp.length() > 0 && x < maxTextX)
    {
      drawOutlinedText(snapTemp, x, midY, TFT_WHITE);

      int tempW = topTimeSprite.textWidth(snapTemp, 2);
      topTimeSprite.drawCircle(x + tempW + 2, midY - 4, 3, TFT_BLACK);
      topTimeSprite.drawCircle(x + tempW + 2, midY - 4, 2, TFT_WHITE);

      String condClean = snapCond;
      if (condClean.startsWith("C "))
      {
        condClean = condClean.substring(2);
      }
      String fullSuffix = "C " + condClean;

      int condX = x + tempW + 6;
      while (fullSuffix.length() > 0 && (condX + topTimeSprite.textWidth(fullSuffix, 2)) > maxTextX)
      {
        fullSuffix.remove(fullSuffix.length() - 1);
      }

      if (fullSuffix.length() > 0)
      {
        drawOutlinedText(fullSuffix, condX, midY, TFT_WHITE);
      }
    }
    else if (x < maxTextX)
    {
      String ssidDisp = WiFi.SSID();
      while (ssidDisp.length() > 0 && (x + topTimeSprite.textWidth(ssidDisp, 2)) > maxTextX)
      {
        ssidDisp.remove(ssidDisp.length() - 1);
      }
      drawOutlinedText(ssidDisp, x, midY, TFT_WHITE);
    }
  }

  topTimeSprite.setTextDatum(TL_DATUM);
  drawSettingsGearIcon(topTimeSprite, SCREEN_W - 13, midY, TFT_WHITE);
  topTimeSprite.pushSprite(0, 0);
}

void initSprites()
{
  topTimeSprite.deleteSprite();
  topTimeSprite.setColorDepth(16);
  topTimeSprite.createSprite(SCREEN_W, TOP_BAR_H);
  topTimeSprite.setSwapBytes(true);

  countdownFgSprite.deleteSprite();
  countdownFgSprite.setColorDepth(16);
  countdownFgSprite.createSprite(SCREEN_W, 32);
  countdownFgSprite.setSwapBytes(true);
}


void drawWhere(bool isArrived)
{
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

  if (labelText.length() == 0)
    labelText = "Holiday";

  tft.loadFont(NotoSansBold36);
  int16_t textW = tft.textWidth(labelText);
  bool useSmooth = (textW <= 308);
  int16_t fontH = useSmooth ? tft.fontHeight() : 26;

  if (!useSmooth)
  {
    tft.unloadFont();
    tft.setFreeFont(&FreeSansBold12pt7b);
    tft.setTextSize(1);
  }

  int16_t boxY = gF1ModeEnabled ? (WHERE_Y - 12) : (WHERE_Y - 4);
  int16_t boxH = fontH + 8;
  if (boxY < TOP_BAR_H + 1)
    boxY = TOP_BAR_H + 1;
  if (boxY + boxH > 88)
    boxH = 88 - boxY;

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
      if (curH <= 0)
        break;

      fillSpriteWithMaldivesSlice(countdownFgSprite, boxY + yOff, curH);

      uint16_t aaBg = countdownFgSprite.readPixel(SCREEN_W / 2, curH / 2);

      if (useSmooth)
        countdownFgSprite.loadFont(NotoSansBold36);
      else
      {
        countdownFgSprite.setFreeFont(&FreeSansBold12pt7b);
        countdownFgSprite.setTextSize(1);
      }

      countdownFgSprite.setTextDatum(MC_DATUM);
      int16_t cx = SCREEN_W / 2;
      int16_t cy = (boxH / 2) + 1 - yOff;

      // Per-pixel anti-aliased drop shadow & foreground (no background box fringe)
      uint16_t shCol = tft.alphaBlend(175, 0x0008, aaBg);
      countdownFgSprite.setTextColor(shCol);
      countdownFgSprite.drawString(labelText, cx + 2, cy + 2);

      uint16_t fgCol = gF1ModeEnabled ? TFT_WHITE : (isArrived ? TFT_GOLD : TFT_WHITE);
      countdownFgSprite.setTextColor(fgCol);
      countdownFgSprite.drawString(labelText, cx, cy);

      if (useSmooth)
        countdownFgSprite.unloadFont();

      countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, SCREEN_W, curH);
    }
  }

  if (useSmooth)
    tft.unloadFont();
  else
    tft.setFreeFont(nullptr);

  tft.setTextDatum(TL_DATUM);

  if (gF1ModeEnabled && subPillText.length() > 0)
  {
    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    int16_t pw = tft.textWidth(subPillText, 2) + 18;
    int16_t ph = 18;
    int16_t px = (SCREEN_W - pw) / 2;
    int16_t py = 65;
    tft.fillRoundRect(px, py, pw, ph, 9, 0x3000);
    tft.drawRoundRect(px, py, pw, ph, 9, UI_DANGER);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, 0x3000);
    tft.drawString(subPillText, SCREEN_W / 2, py + (ph / 2), 2);
    tft.setTextDatum(TL_DATUM);
  }
}

// ============================================================================
// Hostname, Preferences & Boot Status Display
// ============================================================================

constexpr int MAX_WIFI_SLOTS = 5;

// ============================================================================
// Minimal Boot Status Screen (Wi-Fi & NTP Sync with Icons + Progressive Dots)
// ============================================================================
enum BootStepState
{
  BOOT_STEP_PENDING,
  BOOT_STEP_ACTIVE,
  BOOT_STEP_WARN,
  BOOT_STEP_DONE
};

void drawBootWifiIcon(int cx, int cy, uint16_t col)
{
  const uint16_t cardBg = 0x18E3; // UI_CARD
  tft.fillRect(cx - 18, cy - 18, 36, 36, cardBg);
  tft.drawArc(cx, cy + 10, 22, 19, 135, 225, col, cardBg);
  tft.drawArc(cx, cy + 10, 15, 12, 135, 225, col, cardBg);
  tft.drawArc(cx, cy + 10, 8, 5, 135, 225, col, cardBg);
  tft.fillCircle(cx, cy + 10, 3, col);
}

void drawBootClockIcon(int cx, int cy, uint16_t col)
{
  const uint16_t cardBg = 0x18E3; // UI_CARD
  tft.fillRect(cx - 18, cy - 18, 36, 36, cardBg);
  tft.drawCircle(cx, cy, 15, col);
  tft.drawCircle(cx, cy, 14, col);
  tft.drawLine(cx, cy, cx - 6, cy - 6, col);
  tft.drawLine(cx + 1, cy, cx - 5, cy - 6, col);
  tft.drawLine(cx, cy, cx + 8, cy - 7, col);
  tft.drawLine(cx, cy + 1, cx + 8, cy - 6, col);
  tft.fillCircle(cx, cy, 2, col);
}

static BootStepState gBootRowLastState[2] = {(BootStepState)-1, (BootStepState)-1};

void updateBootStepRow(int rowIndex, BootStepState state, const String &line1, const String &line2 = "")
{
  const int16_t cardX = 10;
  const int16_t cardW = SCREEN_W - 20;
  const int16_t cardH = 66;
  const int16_t cardY = (rowIndex == 0) ? 38 : 114;
  const int16_t rowCenterY = cardY + (cardH / 2);
  const int16_t iconX = 44;
  const int16_t textX = 78;
  const int16_t maxTextW = (cardX + cardW) - textX - 10;

  uint16_t cardBorder = 0x39E7; // UI_BORDER
  uint16_t iconCol    = 0x9CD3; // UI_TEXT_MUTED
  uint16_t titleCol   = TFT_SILVER;
  uint16_t subCol     = 0x9CD3;

  if (state == BOOT_STEP_ACTIVE)
  {
    cardBorder = 0x02B0; // UI_ACCENT_DK
    iconCol    = 0x067F; // UI_ACCENT
    titleCol   = TFT_WHITE;
    subCol     = 0x067F; // UI_ACCENT
  }
  else if (state == BOOT_STEP_WARN)
  {
    cardBorder = TFT_ORANGE;
    iconCol    = TFT_YELLOW;
    titleCol   = TFT_YELLOW;
    subCol     = TFT_WHITE;
  }
  else if (state == BOOT_STEP_DONE)
  {
    cardBorder = 0x0386; // UI_SUCCESS_DK
    iconCol    = 0x07E8; // UI_SUCCESS
    titleCol   = 0x07E8; // UI_SUCCESS
    subCol     = TFT_WHITE;
  }

  if (rowIndex < 0 || rowIndex > 1 || gBootRowLastState[rowIndex] != state)
  {
    if (rowIndex >= 0 && rowIndex <= 1)
    {
      gBootRowLastState[rowIndex] = state;
    }
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, 0x18E3); // UI_CARD
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, cardBorder);

    if (rowIndex == 0)
    {
      drawBootWifiIcon(iconX, rowCenterY, iconCol);
    }
    else
    {
      drawBootClockIcon(iconX, rowCenterY, iconCol);
    }
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextPadding(maxTextW);

  if (line2.length() > 0)
  {
    tft.setTextColor(titleCol, 0x18E3);
    tft.drawString(line1, textX, rowCenterY - 17, 2);
    tft.setTextColor(subCol, 0x18E3);
    tft.drawString(line2, textX, rowCenterY + 3, 2);
  }
  else
  {
    tft.setTextColor(titleCol, 0x18E3);
    tft.drawString(line1, textX, rowCenterY - 8, 2);
  }

  tft.setTextPadding(0);
}

void drawBootWelcomeScreen(const String &savedSsid)
{
  gBootRowLastState[0] = (BootStepState)-1;
  gBootRowLastState[1] = (BootStepState)-1;

  drawModernHeader("Startup");

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString("v" + String(FW_VERSION), SCREEN_W - 10, 14, 2);
  tft.setTextDatum(TL_DATUM);

  if (savedSsid.length() > 0)
  {
    updateBootStepRow(0, BOOT_STEP_ACTIVE, "Connecting to Wi-Fi", savedSsid + ".");
  }
  else
  {
    updateBootStepRow(0, BOOT_STEP_WARN, "No saved Wi-Fi", "Starting " + String(otaHostname) + "...");
  }

  updateBootStepRow(1, BOOT_STEP_PENDING, "Waiting for network...", "Time sync pending");

  tft.drawFastHLine(10, 192, SCREEN_W - 20, UI_BORDER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString("Tap screen to calibrate touch", SCREEN_W / 2, 214, 2);
  tft.setTextDatum(TL_DATUM);
}



void drawSetupPortalScreen(const String &apName, bool isFirstBoot)
{
  drawModernHeader("WiFi Setup");

  // Left: Exact same 104x104 QR code card as Settings screen (x = 10..114, y = 38..142)
  String qrData = "WIFI:T:nopass;S:" + apName + ";;";
  drawQrCodeCard(10, 38, 104, qrData);

  // Right: Word-wrapped instructions matching Settings screen (x = 124..312)
  const int16_t rx = 124;
  const int16_t maxW = SCREEN_W - rx - 8;

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);

  // Helper to word-wrap a paragraph and highlight a trailing token in sky-cyan
  auto drawParaWithHighlight = [&](const String &text, const String &highlightToken, int16_t startY) -> int16_t {
    int16_t curY = startY;
    String line = "";
    int start = 0;

    auto renderLine = [&](const String &ln, int16_t yPos) {
      int hlIdx = (highlightToken.length() > 0) ? ln.indexOf(highlightToken) : -1;
      if (hlIdx >= 0)
      {
        String pre = ln.substring(0, hlIdx);
        String post = ln.substring(hlIdx + highlightToken.length());
        tft.setTextColor(TFT_WHITE, UI_BG);
        tft.drawString(pre, rx, yPos, 2);
        int16_t preW = tft.textWidth(pre, 2);

        tft.setTextColor(UI_ACCENT, UI_BG);
        tft.drawString(highlightToken, rx + preW, yPos, 2);
        int16_t hlW = tft.textWidth(highlightToken, 2);

        if (post.length() > 0)
        {
          tft.setTextColor(TFT_WHITE, UI_BG);
          tft.drawString(post, rx + preW + hlW, yPos, 2);
        }
      }
      else
      {
        tft.setTextColor(TFT_WHITE, UI_BG);
        tft.drawString(ln, rx, yPos, 2);
      }
    };

    while (start < (int)text.length())
    {
      int sp = text.indexOf(' ', start);
      String word = (sp < 0) ? text.substring(start) : text.substring(start, sp);
      String testLine = (line.length() == 0) ? word : (line + " " + word);

      if (tft.textWidth(testLine, 2) <= maxW)
      {
        line = testLine;
      }
      else
      {
        renderLine(line, curY);
        curY += 18;
        line = word;
      }
      if (sp < 0) break;
      start = sp + 1;
    }
    if (line.length() > 0)
    {
      renderLine(line, curY);
      curY += 18;
    }
    return curY;
  };

  String p1 = "Scan QR, or connect to " + apName + " on your phone/PCs WiFi.";
  int16_t nextY = drawParaWithHighlight(p1, apName, 38);

  nextY += 8; // Matching 8px spacer between paragraphs
  String p2 = "Wait up to 20s, or browse to http://192.168.4.1.";
  drawParaWithHighlight(p2, "192.168.4.1", nextY);

  // Bottom divider & matching bottom bar (hidden on first-ever boot)
  if (!isFirstBoot)
  {
    const int16_t backX = 224;
    const int16_t btnY  = 197;
    const int16_t backW = 86;
    const int16_t btnH  = 34;
    tft.drawFastHLine(10, 189, SCREEN_W - 20, UI_BORDER);

    // Bottom-left unboxed, greyed-out Wi-Fi icon aligned with Back button (cx = 24, cy = 214)
    {
      int16_t cx = 24;
      int16_t by = btnY + btnH - 8;
      tft.fillCircle(cx, by, 2, UI_TEXT_MUTED);
      for (int r = 7; r <= 17; r += 5)
      {
        for (int deg = -48; deg <= 48; deg += 3)
        {
          float rad = deg * 0.01745329f;
          int16_t px = cx + (int16_t)roundf(sinf(rad) * r);
          int16_t py = by - (int16_t)roundf(cosf(rad) * r);
          tft.drawPixel(px, py, UI_TEXT_MUTED);
          tft.drawPixel(px, py - 1, UI_TEXT_MUTED);
        }
      }
    }

    // Bottom-right Back button matching Settings screen
    drawModernButton(backX, btnY, backW, btnH, "Back", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);
  }
  tft.setTextDatum(TL_DATUM);
}

bool runNonBlockingPortal(WiFiManager &wm, unsigned long timeoutMs, bool *outCancelled)
{
  if (outCancelled)
    *outCancelled = false;

  unsigned long startMs = millis();
  bool wasTouching = true;
  uint16_t tx, ty;

  const int16_t backX = 224;
  const int16_t btnY  = 197;
  const int16_t backW = 86;
  const int16_t btnH  = 34;

  while (millis() - startMs < timeoutMs)
  {
    wm.process();
    LcarsAudio::update();

    if (WiFi.status() == WL_CONNECTED)
    {
      String connectedSsid = WiFi.SSID();
      if (connectedSsid.length() == 0)
        connectedSsid = wm.getWiFiSSID(true);

      String connectedPass = WiFi.psk();
      if (connectedPass.length() == 0)
        connectedPass = wm.getWiFiPass(true);

      saveWifiSlot(connectedSsid, connectedPass);
      wm.stopConfigPortal();
      return false; // Connected successfully
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) &&
          ty >= btnY && ty <= (btnY + btnH))
      {
        playBeep(440, 60);
        // Immediately grey out button and show "Wait..." while WiFiManager shuts down
        drawModernButton(backX, btnY, backW, btnH, "Wait...", UI_CARD_ALT, UI_BORDER, UI_TEXT_MUTED);
        wm.stopConfigPortal();
        if (outCancelled)
          *outCancelled = true;
        return false;
      }
    }
    wasTouching = touching;
    delay(25);
  }

  wm.stopConfigPortal();
  return true; // Timed out silently after 10 minutes
}


void configModeCallback(WiFiManager *myWiFiManager)
{
  String apName = myWiFiManager->getConfigPortalSSID();
  Serial.printf("WiFi connect failed; entered AP mode: %s\n", apName.c_str());
  drawSetupPortalScreen(apName, false);
}




void drawWifiSignalBars(int x, int y)
{
  int32_t rssi = WiFi.RSSI();
  int bars = 0;
  uint16_t activeCol = TFT_GREEN;

  if (WiFi.status() == WL_CONNECTED)
  {
    if (rssi >= -55)
    {
      bars = 4;
      activeCol = TFT_GREEN;
    }
    else if (rssi >= -67)
    {
      bars = 3;
      activeCol = TFT_GREEN;
    }
    else if (rssi >= -78)
    {
      bars = 2;
      activeCol = TFT_YELLOW;
    }
    else
    {
      bars = 1;
      activeCol = TFT_RED;
    }
  }

  for (int i = 0; i < 4; i++)
  {
    int barH = 3 + (i * 3);
    int barX = x + (i * 4);
    int barY = y + (13 - barH);
    if (i < bars)
    {
      topTimeSprite.fillRect(barX, barY, 3, barH, activeCol);
    }
    else
    {
      uint16_t bgPix = topTimeSprite.readPixel(barX + 1, barY + (barH / 2));
      topTimeSprite.fillRect(barX, barY, 3, barH, tft.alphaBlend(110, TFT_LIGHTGREY, bgPix));
    }
  }
}

void displaySSIDAndWhen()
{
  displayCurrentTimeSprite(time(nullptr));
}


// ============================================================================
// Automatic Nighttime Backlight Dimming (Smooth 30s PWM Fade)
// ============================================================================
#ifndef TFT_BL
constexpr uint8_t TFT_BL_PIN = 15; // AZ-Touch MOD default backlight GPIO
#else
constexpr uint8_t TFT_BL_PIN = TFT_BL;
#endif



void openWifiSetupDirect(bool isArrived)
{
  playBeep(880, 60);
  otaServer.stop();

  WiFi.disconnect(false);
  delay(100);
  WiFi.mode(WIFI_AP_STA);

  WiFiManager wifiManager;
  wifiManager.setDebugOutput(false);
  std::vector<const char *> wmMenu = {"wifi", "exit"};
  wifiManager.setMenu(wmMenu);
  wifiManager.setBreakAfterConfig(true);
  wifiManager.setConfigPortalTimeout(600);

  String apName = String(otaHostname);
  drawSetupPortalScreen(apName, false);

  wifiManager.setConfigPortalBlocking(false);
  wifiManager.startConfigPortal(apName.c_str());

  bool portalCancelled = false;
  runNonBlockingPortal(wifiManager, 600000UL, &portalCancelled);

  wifiManager.setConfigPortalBlocking(true);

  if (!portalCancelled && WiFi.status() == WL_CONNECTED)
  {
    if (WiFi.SSID().length() > 0)
    {
      saveWifiSlot(WiFi.SSID(), WiFi.psk());
    }
  }
  else
  {
    WiFi.mode(WIFI_STA);
    WiFiMulti wmReconnect;
    String dummyLbl;
    if (loadSavedWifiSlots(wmReconnect, dummyLbl) > 0)
    {
      wmReconnect.run(5000);
    }
  }
  otaServer.begin();

  if (gF1ModeEnabled)
  {
    gSelectedF1Round = -1;
    if (hasF1ScheduleLoaded())
      drawF1MainStatic();
    else
      drawF1SplashScreen();
  }
  else
  {
    tft.fillScreen(TFT_BLACK);
    displaySSIDAndWhen();
    drawStaticBackgroundImage();
    drawWhere(isArrived);
    if (gWeatherEnabled)
    {
      drawWeatherBadge();
    }
  }

  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();
}

void openSystemTelemetryScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  drawModernHeader("System Stats");

  const int16_t backX = 216, backW = 94, btnY = 197, btnH = 34;
  tft.drawFastHLine(10, 191, 300, 0x3186);
  drawModernButton(backX, btnY, backW, btnH, "Back", 0x6000, 0xF800, TFT_WHITE);

  auto renderStats = [&]() {
    tft.fillRect(0, 26, 320, 163, TFT_BLACK);

    const int16_t cardX = 10, cardW = 300;
    tft.fillRoundRect(cardX, 30, cardW, 74, 8, 0x18E3);
    tft.drawRoundRect(cardX, 30, cardW, 74, 8, 0x3186);

    tft.fillRoundRect(cardX, 110, cardW, 74, 8, 0x18E3);
    tft.drawRoundRect(cardX, 110, cardW, 74, 8, 0x3186);

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);

    // Card 1: Memory & Uptime
    uint32_t freeHeap = ESP.getFreeHeap() / 1024;
    uint32_t minHeap = ESP.getMinFreeHeap() / 1024;
    uint32_t psramFree = ESP.getFreePsram() / 1024;
    unsigned long upSec = millis() / 1000UL;
    unsigned long upHrs = upSec / 3600UL;
    unsigned long upMins = (upSec % 3600UL) / 60UL;

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, 0x18E3);
    tft.drawString("Hardware & Memory", cardX + 10, 42, 2);

    tft.setTextColor(TFT_SILVER, 0x18E3);
    tft.drawString("Heap: " + String(freeHeap) + " KB (Min " + String(minHeap) + " KB)", cardX + 10, 62, 2);
    tft.drawString("PSRAM: " + String(psramFree) + " KB  |  Up: " + String(upHrs) + "h " + String(upMins) + "m", cardX + 10, 82, 2);

    // Card 2: Network & Firmware
    tft.setTextColor(0x3E7F, 0x18E3);
    tft.drawString("Network & Firmware", cardX + 10, 122, 2);

    tft.setTextColor(TFT_SILVER, 0x18E3);
    String wifiLine = (WiFi.status() == WL_CONNECTED)
                          ? (WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm)")
                          : "Disconnected";
    tft.drawString("Wi-Fi: " + wifiLine, cardX + 10, 142, 2);
    tft.drawString("FW: " + String(FW_VERSION) + "  |  MaxLoop: " + String(gMaxLoopMs) + " ms", cardX + 10, 162, 2);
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

    if (millis() - lastRefreshMs >= 2000UL)
    {
      lastRefreshMs = millis();
      renderStats();
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        break;
      }
    }
    wasTouching = touching;
    delay(25);
  }
}

void openWebPortalScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  const int16_t infoX = 10, iconBtnW = 46;
  const int16_t wifiX = 62;
  const int16_t graphX = 114;
  const int16_t backX = 216, backW = 94;
  const int16_t btnY = 197, btnH = 34;

  auto drawSettingsQrPage = [&]() {
    drawModernHeader("Settings");
    tft.drawFastHLine(10, 191, 300, 0x3186);

    // 1. Info "(i)" icon button -> About / System Telemetry
    tft.fillRoundRect(infoX, btnY, iconBtnW, btnH, 7, 0x18E3);
    tft.drawRoundRect(infoX, btnY, iconBtnW, btnH, 7, 0x4B95);
    int16_t icx = infoX + iconBtnW / 2, icy = btnY + btnH / 2;
    tft.drawCircle(icx, icy, 9, 0x5E7F);
    tft.fillCircle(icx, icy - 4, 1, TFT_WHITE);
    tft.fillRect(icx - 1, icy - 1, 3, 6, TFT_WHITE);

    // 2. Wi-Fi icon button -> Wi-Fi Setup
    tft.fillRoundRect(wifiX, btnY, iconBtnW, btnH, 7, 0x18E3);
    tft.drawRoundRect(wifiX, btnY, iconBtnW, btnH, 7, 0x4B95);
    int16_t wcx = wifiX + iconBtnW / 2, wcy = btnY + btnH / 2 + 6;
    tft.fillCircle(wcx, wcy, 2, TFT_WHITE);
    tft.drawArc(wcx, wcy, 6, 5, 135, 225, TFT_SILVER, 0x18E3);
    tft.drawArc(wcx, wcy, 10, 9, 135, 225, TFT_WHITE, 0x18E3);
    tft.drawArc(wcx, wcy, 14, 13, 135, 225, 0x5E7F, 0x18E3);

    // 3. Task-Manager ECG Pulse icon button -> showSystemMonitorScreen()
    tft.fillRoundRect(graphX, btnY, iconBtnW, btnH, 7, 0x18E3);
    tft.drawRoundRect(graphX, btnY, iconBtnW, btnH, 7, 0x4B95);
    int16_t gcx = graphX + iconBtnW / 2, gcy = btnY + btnH / 2;
    tft.drawRoundRect(gcx - 13, gcy - 9, 26, 18, 2, TFT_SILVER);
    tft.fillRect(gcx - 11, gcy - 7, 22, 14, 0x0922);
    tft.drawLine(gcx - 10, gcy + 1, gcx - 6, gcy + 1, 0x2F6B);
    tft.drawLine(gcx - 6, gcy + 1, gcx - 3, gcy - 5, 0x2F6B);
    tft.drawLine(gcx - 3, gcy - 5, gcx + 1, gcy + 5, 0x2F6B);
    tft.drawLine(gcx + 1, gcy + 5, gcx + 4, gcy - 1, 0x2F6B);
    tft.drawLine(gcx + 4, gcy - 1, gcx + 10, gcy - 1, 0x2F6B);

    // 4. Blue Back button
    drawModernButton(backX, btnY, backW, btnH, "Back", 0x0A4F, 0x3E7F, TFT_WHITE);

    const int16_t cardX = 10, cardY = 32, cardW = 300, cardH = 152;
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, 0x18E3);
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, 0x4B95);

    String ipUrl = "http://" + WiFi.localIP().toString();
    String mdnsUrl = "http://" + String(otaHostname) + ".local";

    const int16_t qrBoxX = cardX + 12, qrBoxY = cardY + 18, qrBoxSize = 116;
    drawQrCodeCard(qrBoxX, qrBoxY, qrBoxSize, ipUrl);

    int16_t rx = qrBoxX + qrBoxSize + 10;
    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(TL_DATUM);

    tft.setTextColor(TFT_WHITE, 0x18E3);
    tft.drawString("Scan QR to change", rx, cardY + 14, 2);
    tft.drawString("settings, or browse to:", rx, cardY + 31, 2);

    tft.setTextColor(0x07E0, 0x18E3);
    tft.drawString(ipUrl, rx, cardY + 54, 2);

    tft.setTextColor(0x5E7F, 0x18E3);
    tft.drawString(mdnsUrl, rx, cardY + 73, 2);

    tft.setTextColor(TFT_GOLD, 0x18E3);
    tft.drawString("Must be on Wi-Fi:", rx, cardY + 102, 2);

    String ssidStr = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : String("Not connected");
    while (ssidStr.length() > 8 && tft.textWidth(ssidStr, 2) > 152)
    {
      ssidStr.remove(ssidStr.length() - 1);
    }
    tft.setTextColor(TFT_SILVER, 0x18E3);
    tft.drawString(ssidStr, rx, cardY + 119, 2);
  };

  drawSettingsQrPage();

  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= infoX && tx <= (infoX + iconBtnW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepHigh();
        openSystemTelemetryScreen();
        drawSettingsQrPage();
      }
      else if (tx >= wifiX && tx <= (wifiX + iconBtnW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepHigh();
        openWifiSetupDirect(false);
        drawSettingsQrPage();
      }
      else if (tx >= graphX && tx <= (graphX + iconBtnW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepHigh();
        showSystemMonitorScreen();
        drawSettingsQrPage();
      }
      else if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        break;
      }
    }
    wasTouching = touching;
    delay(25);
  }
}

void openInAppSetup()
{
  const int16_t mainW = 149;
  const int16_t mainH = 56;
  const int16_t mainGapX = 8;
  const int16_t mainGapY = 6;
  const int16_t mainStartX = 7;
  const int16_t mainStartY = 34;

  const int16_t togW = 74;
  const int16_t togH = 72;
  const int16_t togGap = 6;
  const int16_t botY = 160;
  const int16_t startBtnX = 247;
  const int16_t startBtnW = 66;

  const uint16_t BG_MAIN     = 0x0841;
  const uint16_t TILE_BG     = 0x18E3;
  const uint16_t TILE_BORDER = 0x4B95;
  const uint16_t TOG_BG      = 0x3186;
  const uint16_t TOG_BORDER  = 0x83A0;

  auto mainX = [&](int col) -> int16_t { return mainStartX + col * (mainW + mainGapX); };
  auto mainY = [&](int row) -> int16_t { return mainStartY + row * (mainH + mainGapY); };
  auto togX  = [&](int idx) -> int16_t { return mainStartX + idx * (togW + togGap); };

  auto drawMainFrame = [&](int col, int row) {
    int16_t x = mainX(col), y = mainY(row);
    tft.fillRoundRect(x, y, mainW, mainH, 8, TILE_BG);
    tft.drawRoundRect(x, y, mainW, mainH, 8, TILE_BORDER);
  };

  auto drawTogFrame = [&](int idx) {
    int16_t x = togX(idx);
    tft.fillRoundRect(x, botY, togW, togH, 8, TOG_BG);
    tft.drawRoundRect(x, botY, togW, togH, 8, TOG_BORDER);
  };

  auto drawTileLabel = [&](int16_t cx, int16_t yTop, const char *lbl, uint16_t col = TFT_WHITE) {
    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(col, TILE_BG);
    tft.drawString(lbl, cx, yTop + 44, 2);
  };

  auto drawRainTile = [&]() {
    int16_t x = mainX(0), y = mainY(0), cx = x + mainW / 2, cy = y + 20;
    bool on = gWeatherEnabled;
    drawMainFrame(0, 0);

    int16_t dcx = on ? (cx - 14) : cx;
    uint16_t dropCol  = on ? 0x5E7F : TFT_DARKGREY;
    uint16_t innerCol = on ? 0x1A68 : 0x2104;
    uint16_t shineCol = on ? TFT_WHITE : TFT_SILVER;

    tft.fillCircle(dcx, cy + 3, 10, dropCol);
    tft.fillTriangle(dcx - 10, cy + 1, dcx + 10, cy + 1, dcx, cy - 13, dropCol);
    tft.fillCircle(dcx, cy + 3, 6, innerCol);
    tft.fillTriangle(dcx - 6, cy + 1, dcx + 6, cy + 1, dcx, cy - 9, innerCol);
    tft.drawLine(dcx - 5, cy, dcx - 2, cy - 5, shineCol);

    if (on)
    {
      tft.setFreeFont(nullptr);
      tft.setTextFont(2);
      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(TFT_WHITE, TILE_BG);
      tft.drawString(gRainAsPercent ? "%" : "mm", dcx + 15, cy + 1, 2);
    }

    drawTileLabel(cx, y, "Rain", on ? TFT_WHITE : TFT_SILVER);
  };

  auto drawIssTile = [&]() {
    int16_t x = mainX(1), y = mainY(0), cx = x + mainW / 2, cy = y + 19;
    drawMainFrame(1, 0);

    tft.drawFastHLine(cx - 34, cy, 68, TFT_SILVER);
    tft.drawFastHLine(cx - 34, cy - 1, 68, TFT_LIGHTGREY);

    auto drawSolarWing = [&](int16_t wx, int16_t wy) {
      tft.fillRect(wx, wy, 17, 9, 0x1B9F);
      tft.drawRect(wx, wy, 17, 9, 0x7E7F);
      tft.drawFastVLine(wx + 5, wy, 9, 0x7E7F);
      tft.drawFastVLine(wx + 11, wy, 9, 0x7E7F);
      tft.drawFastHLine(wx, wy + 4, 17, 0x5E7F);
    };

    drawSolarWing(cx - 33, cy - 12);
    drawSolarWing(cx - 33, cy + 3);
    drawSolarWing(cx + 16, cy - 12);
    drawSolarWing(cx + 16, cy + 3);

    tft.fillRoundRect(cx - 11, cy - 5, 22, 10, 3, TFT_WHITE);
    tft.fillRect(cx - 4, cy - 6, 8, 12, TFT_GOLD);
    tft.fillRect(cx - 3, cy - 10, 6, 4, TFT_SILVER);
    tft.fillRect(cx - 3, cy + 6, 6, 4, TFT_SILVER);
    tft.drawFastHLine(cx - 6, cy - 8, 12, TFT_WHITE);
    tft.drawFastHLine(cx - 6, cy + 8, 12, TFT_WHITE);

    drawTileLabel(cx, y, "ISS");
  };

  auto drawPlanetsTile = [&]() {
    int16_t x = mainX(0), y = mainY(1), cx = x + mainW / 2, cy = y + 19;
    drawMainFrame(0, 1);

    tft.drawEllipse(cx, cy, 28, 7, 0xCE59);
    tft.drawEllipse(cx, cy, 24, 6, 0x9CD3);
    tft.fillCircle(cx, cy, 11, 0xE580);
    tft.fillCircle(cx - 3, cy - 3, 8, 0xFEA0);
    tft.fillCircle(cx - 4, cy - 4, 4, 0xFFE8);
    tft.drawFastHLine(cx - 8, cy - 1, 16, 0xD4A0);
    tft.drawFastHLine(cx - 7, cy + 3, 14, 0xC420);
    for (int dx = -27; dx <= 27; dx++)
    {
      float nx = dx / 27.0f;
      int16_t ry = (int16_t)roundf(sqrtf(fmaxf(0.0f, 1.0f - nx * nx)) * 6.8f);
      tft.drawPixel(cx + dx, cy + ry, TFT_WHITE);
      tft.drawPixel(cx + dx, cy + ry + 1, TFT_GOLD);
    }
    tft.fillCircle(cx + 22, cy - 10, 3, 0x7E7F);
    tft.fillCircle(cx + 21, cy - 11, 1, TFT_WHITE);

    drawTileLabel(cx, y, "Planets");
  };

  auto drawSettingsTile = [&]() {
    int16_t x = mainX(1), y = mainY(1), cx = x + mainW / 2, cy = y + 19;
    drawMainFrame(1, 1);

    for (int a = 0; a < 8; a++)
    {
      float rad = a * 0.785398f;
      int16_t gx = cx + (int16_t)roundf(cosf(rad) * 11.5f);
      int16_t gy = cy + (int16_t)roundf(sinf(rad) * 11.5f);
      tft.fillCircle(gx, gy, 3, TFT_SILVER);
    }
    tft.fillCircle(cx, cy, 9, TFT_SILVER);
    tft.fillCircle(cx, cy, 4, TILE_BG);

    drawTileLabel(cx, y, "Settings");
  };

  auto drawAudioToggle = [&]() {
    int16_t cx = togX(0) + togW / 2;
    bool on = gSoundEnabled;
    int16_t cy = on ? (botY + togH / 2) : (botY + 27);
    drawTogFrame(0);

    uint16_t bodyCol = on ? 0xCE59 : 0x5AEB;
    uint16_t coneCol = on ? TFT_WHITE : 0x8410;

    tft.fillRoundRect(cx - 18, cy - 6, 9, 13, 2, bodyCol);
    tft.fillTriangle(cx - 10, cy - 6, cx + 3, cy - 14, cx + 3, cy + 14, coneCol);
    tft.fillTriangle(cx - 10, cy - 6, cx - 10, cy + 6, cx + 3, cy + 14, coneCol);
    tft.drawFastVLine(cx - 10, cy - 6, 13, 0x7BEF);
    tft.fillRect(cx + 3, cy - 4, 2, 9, on ? 0x5E7F : 0x632C);

    if (on)
    {
      tft.drawArc(cx + 3, cy, 10, 8, 45, 135, 0x5E7F, TOG_BG);
      tft.drawArc(cx + 3, cy, 16, 14, 45, 135, TFT_GOLD, TOG_BG);
    }
    else
    {
      for (int d = -1; d <= 1; d++)
      {
        tft.drawLine(cx + 8, cy - 6 + d, cx + 18, cy + 6 + d, 0xF800);
        tft.drawLine(cx + 18, cy - 6 + d, cx + 8, cy + 6 + d, 0xF800);
      }
      tft.setFreeFont(nullptr);
      tft.setTextFont(2);
      tft.setTextSize(1);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_SILVER, TOG_BG);
      tft.drawString("Muted", cx, botY + 58, 2);
    }
  };

  auto drawDimToggle = [&]() {
    int16_t cx = togX(1) + togW / 2;
    bool on = gDimmerEnabled;
    int16_t cy = on ? (botY + 27) : (botY + togH / 2);
    drawTogFrame(1);

    tft.fillCircle(cx, cy, 17, on ? 0x10A4 : 0x18E3);

    uint16_t moonOuter = on ? 0xFD20 : 0x5AEB;
    uint16_t moonInner = on ? 0xFFE6 : 0x7BEF;
    tft.fillCircle(cx - 3, cy + 1, 12, moonOuter);
    tft.fillCircle(cx - 4, cy, 10, moonInner);
    tft.fillCircle(cx + 4, cy - 4, 10, on ? 0x10A4 : 0x18E3);

    if (on)
    {
      auto drawStar4 = [&](int16_t sx, int16_t sy, int16_t r, uint16_t col) {
        tft.drawFastHLine(sx - r, sy, r * 2 + 1, col);
        tft.drawFastVLine(sx, sy - r, r * 2 + 1, col);
        tft.fillCircle(sx, sy, 1, col);
      };
      drawStar4(cx + 9, cy - 8, 3, TFT_WHITE);
      drawStar4(cx + 11, cy + 3, 2, TFT_GOLD);
      tft.fillCircle(cx + 3, cy - 11, 1, TFT_SILVER);

      tft.setFreeFont(nullptr);
      tft.setTextFont(2);
      tft.setTextSize(1);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_WHITE, TOG_BG);
      tft.drawString("Dim On", cx, botY + 58, 2);
    }
  };

  auto drawModeToggle = [&]() {
    int16_t cx = togX(2) + togW / 2;
    int16_t cy = botY + 27;
    bool isF1 = gF1ModeEnabled;
    drawTogFrame(2);

    if (isF1)
    {
      // Compact bold red F1 logo centered in the Mode tile
      const uint16_t F1_RED = 0xE8E0;
      tft.fillTriangle(cx - 26, cy + 8, cx - 16, cy - 8, cx - 20, cy + 8, F1_RED);
      tft.fillTriangle(cx - 16, cy - 8, cx - 11, cy - 8, cx - 20, cy + 8, F1_RED);
      tft.fillCircle(cx - 14, cy - 5, 3, F1_RED);
      tft.fillRect(cx - 14, cy - 8, 25, 5, F1_RED);
      tft.fillTriangle(cx + 11, cy - 8, cx + 16, cy - 8, cx + 11, cy - 3, F1_RED);

      tft.fillTriangle(cx - 17, cy + 8, cx - 11, cy - 2, cx - 12, cy + 8, F1_RED);
      tft.fillTriangle(cx - 11, cy - 2, cx - 7, cy - 2, cx - 12, cy + 8, F1_RED);
      tft.fillCircle(cx - 9, cy + 1, 2, F1_RED);
      tft.fillRect(cx - 9, cy - 2, 16, 4, F1_RED);
      tft.fillTriangle(cx + 7, cy - 2, cx + 11, cy - 2, cx + 7, cy + 2, F1_RED);

      tft.fillTriangle(cx + 9, cy + 8, cx + 18, cy - 8, cx + 24, cy - 8, F1_RED);
      tft.fillTriangle(cx + 9, cy + 8, cx + 24, cy - 8, cx + 15, cy + 8, F1_RED);
    }
    else
    {
      tft.fillCircle(cx + 11, cy - 9, 5, 0xFEA0);
      tft.fillCircle(cx + 11, cy - 9, 3, 0xFFE8);

      tft.fillRect(cx - 21, cy + 10, 42, 3, 0x259A);
      tft.fillEllipse(cx - 2, cy + 11, 17, 3, 0xFEA0);
      tft.drawFastHLine(cx - 15, cy + 10, 26, 0xFFE6);

      for (int s = 0; s <= 14; s++)
      {
        int16_t tx = cx - 2 - (s / 5);
        int16_t ty = cy + 9 - s;
        tft.drawFastHLine(tx - 1, ty, 3, (s % 3 == 0) ? 0x79E0 : 0xA280);
      }

      int16_t topX = cx - 5, topY = cy - 6;
      tft.drawLine(topX, topY, topX - 15, topY - 4, 0x2F6B);
      tft.drawLine(topX, topY - 1, topX - 15, topY - 5, 0x5F73);
      tft.drawLine(topX, topY, topX - 13, topY + 5, 0x2F6B);
      tft.drawLine(topX, topY, topX - 6,  topY - 9, 0x5F73);
      tft.drawLine(topX, topY, topX + 14, topY - 4, 0x2F6B);
      tft.drawLine(topX, topY - 1, topX + 14, topY - 5, 0x5F73);
      tft.drawLine(topX, topY, topX + 12, topY + 5, 0x2F6B);
      tft.drawLine(topX, topY, topX + 5,  topY - 9, 0x5F73);

      tft.fillCircle(topX - 2, topY + 2, 2, 0x6180);
      tft.fillCircle(topX + 2, topY + 2, 2, 0x6180);
    }

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, TOG_BG);
    tft.drawString("Mode", cx, botY + 58, 2);
  };
  auto drawStartButton = [&]() {
    tft.fillRoundRect(startBtnX, botY, startBtnW, togH, 8, 0x2D88);
    tft.drawRoundRect(startBtnX, botY, startBtnW, togH, 8, 0x5F73);
    int16_t cx = startBtnX + startBtnW / 2;
    int16_t cy = botY + togH / 2;
    tft.fillTriangle(cx - 9, cy - 13, cx - 9, cy + 13, cx + 13, cy, TFT_WHITE);
  };

  auto redrawAllSetup = [&]() {
    tft.fillScreen(BG_MAIN);

    tft.fillRoundRect(10, 5, 4, 18, 2, 0x3E7F);
    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_WHITE, BG_MAIN);
    tft.drawString("Status", 20, 14, 2);

    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(TFT_SILVER, BG_MAIN);
    String verStr = String(FW_VERSION);
    if (!verStr.startsWith("v"))
      verStr = "v" + verStr;
    tft.drawString(verStr, 310, 14, 2);
    tft.drawFastHLine(0, 28, 320, 0x2965);

    drawRainTile();
    drawIssTile();
    drawPlanetsTile();
    drawSettingsTile();
    drawAudioToggle();
    drawDimToggle();
    drawModeToggle();
    drawStartButton();
    tft.setTextDatum(TL_DATUM);
  };

  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();
  redrawAllSetup();
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      int hitCol = -1, hitRow = -1;
      for (int r = 0; r < 2; r++)
      {
        for (int c = 0; c < 2; c++)
        {
          if (tx >= mainX(c) && tx <= mainX(c) + mainW && ty >= mainY(r) && ty <= mainY(r) + mainH)
          {
            hitCol = c;
            hitRow = r;
          }
        }
      }

      if (hitRow == 0 && hitCol == 0) // Rain (mm / % / dimmed Off)
      {
        if (!gWeatherEnabled) { gWeatherEnabled = true; gRainAsPercent = false; }
        else if (!gRainAsPercent) { gRainAsPercent = true; }
        else { gWeatherEnabled = false; }
        prefs.begin("display", false);
        prefs.putBool("weather_enabled", gWeatherEnabled);
        prefs.putBool("rain_as_percent", gRainAsPercent);
        prefs.end();
        playBeep(980, 45);
        drawRainTile();
      }
      else if (hitRow == 0 && hitCol == 1) // ISS
      {
        playBeep(1047, 50);
        openIssTrackerScreen();
        redrawAllSetup();
      }
      else if (hitRow == 1 && hitCol == 0) // Planets
      {
        playBeep(1047, 50);
        openPlanetsTrackerScreen();
        redrawAllSetup();
      }
      else if (hitRow == 1 && hitCol == 1) // Settings
      {
        playBeep(880, 50);
        openWebPortalScreen();
        redrawAllSetup();
      }
      else if (ty >= botY - 4 && ty <= (botY + togH + 6))
      {
        if (tx >= togX(0) && tx <= togX(0) + togW) // Audio toggle
        {
          gSoundEnabled = !gSoundEnabled;
          LcarsAudio::setEnabled(gSoundEnabled);
          prefs.begin("display", false);
          prefs.putBool("sound_enabled", gSoundEnabled);
          prefs.end();
          if (gSoundEnabled) playBeep(1047, 50);
          drawAudioToggle();
        }
        else if (tx >= togX(1) && tx <= togX(1) + togW) // Dim toggle
        {
          gDimmerEnabled = !gDimmerEnabled;
          prefs.begin("display", false);
          prefs.putBool("auto_dim", gDimmerEnabled);
          prefs.end();
          playBeep(980, 45);
          drawDimToggle();
        }
        else if (tx >= togX(2) && tx <= togX(2) + togW) // Mode toggle (Holiday / F1)
        {
          gF1ModeEnabled = !gF1ModeEnabled;
          prefs.begin("display", false);
          prefs.putBool("formula1_mode", gF1ModeEnabled);
          prefs.end();
          playBeep(1047, 50);
          drawModeToggle();
        }
        else if (tx >= (startBtnX - 4)) // Play (Start)
        {
          playBeep(1047, 60);
          break;
        }
      }
    }

    wasTouching = touching;
    delay(25);
  }

  initSprites();
  if (gF1ModeEnabled)
  {
    drawF1MainStatic();
  }
  else
  {
    tft.fillScreen(TFT_BLACK);
    displaySSIDAndWhen();
    drawStaticBackgroundImage();
    drawWhere(false);
    if (gWeatherEnabled)
    {
      drawWeatherBadge();
    }
  }
}

void drawCountdownLeft(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawLocal)
{
  if (gF1ModeEnabled && !inDimClockMode)
    return;

  const int16_t boxH = 52;
  const int16_t boxY = inDimClockMode ? ((SCREEN_H - boxH) / 2) : 164; // Vertically centered (y = 94) in dim mode
  const int16_t halfH = boxH / 2;

  if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < halfH)
  {
    countdownFgSprite.deleteSprite();
    countdownFgSprite.setColorDepth(16);
    if (countdownFgSprite.createSprite(SCREEN_W, 32) == nullptr)
      return;
  }

  int activeMode = countdownClockMode;
  if (isArrived && activeMode == 0)
  {
    activeMode = 1;
  }

  // Soft low-glare slate-grey in dim night mode instead of bright white
  uint16_t mainCol = inDimClockMode ? 0x5AEB : gClockColor565;
  uint16_t shadowCol = (inDimClockMode || gClockColorIsBright) ? 0x0008 : TFT_WHITE;

  char mainStr[20];
  if (activeMode == 0)
  {
    if (days > 0)
      snprintf(mainStr, sizeof(mainStr), "%d.%02d:%02d:%02d", constrain(days, 0, 999), hours, mins, secs);
    else
      snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", hours, mins, secs);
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
    else
    {
      localtime_r(&rawLocal, &dispTm);
    }
    snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", dispTm.tm_hour, dispTm.tm_min, dispTm.tm_sec);
  }

  int len = strlen(mainStr);
  bool compact = (len >= 11); // e.g. "107.16:36:32" (12 chars -> 9*27 + 3*11 = 276px, clean spacing)
  const int16_t digitW = compact ? 27 : 28;
  const int16_t sepW   = compact ? 11 : 13;

  int16_t totalW = 0;
  for (int i = 0; i < len; i++)
  {
    bool isSep = (mainStr[i] == ':' || mainStr[i] == '.');
    totalW += isSep ? sepW : digitW;
  }
  const int16_t startX = (SCREEN_W - totalW) / 2;

  for (int half = 0; half < 2; half++)
  {
    int16_t yOff = half * halfH;

    if (inDimClockMode)
      countdownFgSprite.fillSprite(TFT_BLACK);
    else
      fillSpriteWithMaldivesSlice(countdownFgSprite, boxY + yOff, halfH);

    uint16_t aaBg = inDimClockMode ? TFT_BLACK : countdownFgSprite.readPixel(SCREEN_W / 2, halfH / 2);
    uint16_t shCol = tft.alphaBlend(185, shadowCol, aaBg);

    countdownFgSprite.loadFont(NotoSansBold48Digits);
    countdownFgSprite.setTextDatum(MC_DATUM);

    int16_t cy = (boxH / 2) + 1 - yOff;

    auto drawTabularPass = [&](int16_t dx, int16_t dy, uint16_t fg) {
      int16_t cx = startX;
      char chStr[2] = {0, 0};
      for (int i = 0; i < len; i++)
      {
        char ch = mainStr[i];
        bool isSep = (ch == ':' || ch == '.');
        int16_t cellW = isSep ? sepW : digitW;
        if (ch == ':' && !showColon)
        {
          cx += cellW;
          continue;
        }
        countdownFgSprite.setTextColor(fg);
        chStr[0] = ch;
        countdownFgSprite.drawString(chStr, cx + (cellW / 2) + dx, cy + dy);
        cx += cellW;
      }
    };

    if (!inDimClockMode)
    {
      drawTabularPass(2, 2, shCol);
      drawTabularPass(0, 0, mainCol);
    }
    else
    {
      drawTabularPass(0, 0, mainCol);
    }

    countdownFgSprite.unloadFont();
    countdownFgSprite.setTextDatum(TL_DATUM);

    countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, SCREEN_W, halfH);
  }
}

// Converts a UTC broken-down struct tm to Unix epoch seconds (timegm replacement)
time_t utcTmToEpoch(const struct tm &t)
{
  int year = t.tm_year + 1900;
  int month = t.tm_mon + 1; // 1..12
  int day = t.tm_mday;

  if (month <= 2)
  {
    year -= 1;
    month += 12;
  }

  long days = 365L * year + year / 4 - year / 100 + year / 400 +
              (153 * (month - 3) + 2) / 5 + day - 719469L;
  return (time_t)(days * 86400L + t.tm_hour * 3600L + t.tm_min * 60L + t.tm_sec);
}

// Fallback time sync using HTTP/HTTPS "Date" response header when UDP NTP is blocked
// Fallback time sync using HTTP/HTTPS "Date" response header when UDP NTP is blocked
bool syncTimeFromHttpHeader()
{
  const char *urls[] = {
      "http://google.com",
      "https://google.com"};

  for (int u = 0; u < 2; u++)
  {
    HTTPClient http;
    http.setTimeout(4000);
    const char *headerKeys[] = {"Date"};
    http.collectHeaders(headerKeys, 1);

    bool begun = false;
    WiFiClient plainClient;
    WiFiClientSecure secClient;

    if (u == 0)
    {
      begun = http.begin(plainClient, urls[u]);
    }
    else
    {
      secClient.setInsecure();
      begun = http.begin(secClient, urls[u]);
    }

    if (!begun)
      continue;

    int code = http.sendRequest("HEAD");
    String dateHdr = http.header("Date");
    http.end();

    // Expected format: "Fri, 27 Nov 2026 17:20:00 GMT"
    if (code > 0 && dateHdr.length() >= 25)
    {
      int commaIdx = dateHdr.indexOf(',');
      String d = (commaIdx >= 0) ? dateHdr.substring(commaIdx + 1) : dateHdr;
      d.trim(); // "27 Nov 2026 17:20:00 GMT"

      int day = d.substring(0, 2).toInt();
      String monStr = d.substring(3, 6);
      int year = d.substring(7, 11).toInt();
      int hour = d.substring(12, 14).toInt();
      int min = d.substring(15, 17).toInt();
      int sec = d.substring(18, 20).toInt();

      const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                              "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
      int mon = -1;
      for (int m = 0; m < 12; m++)
      {
        if (monStr.equalsIgnoreCase(months[m]))
        {
          mon = m;
          break;
        }
      }

      if (mon >= 0 && year >= 2024 && day >= 1 && day <= 31)
      {
        struct tm utcTm = {};
        utcTm.tm_year = year - 1900;
        utcTm.tm_mon = mon;
        utcTm.tm_mday = day;
        utcTm.tm_hour = hour;
        utcTm.tm_min = min;
        utcTm.tm_sec = sec;

        time_t epoch = utcTmToEpoch(utcTm);
        struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
        settimeofday(&tv, nullptr);
        Serial.printf("[TIME] Synced via HTTP Date header (%s): %s\n", urls[u], dateHdr.c_str());
        return true;
      }
    }
  }
  return false;
}



bool isClockModePillVisible = false;
unsigned long clockModePillShownMs = 0;
constexpr unsigned long CLOCK_MODE_PILL_MS = 2500UL;


void restoreClockModePillBackground()
{
  if (inDimClockMode)
  {
    tft.fillRect(0, 152, SCREEN_W, 24, TFT_BLACK);
  }
  else
  {
    const int16_t stripY = 218;
    const int16_t stripH = SCREEN_H - stripY;
    fillSpriteWithMaldivesSlice(countdownFgSprite, stripY, stripH);
    countdownFgSprite.pushSprite(0, stripY, 0, 0, SCREEN_W, stripH);
  }
}

void hideClockModePill()
{
  if (!isClockModePillVisible)
    return;

  isClockModePillVisible = false;
  restoreClockModePillBackground();
}

void showClockModePill(bool isArrived)
{
  if (isForecastPillVisible)
  {
    hideForecastPill();
  }

  int activeMode = countdownClockMode;
  if (isArrived && activeMode == 0)
  {
    activeMode = 1;
  }

  String label;
  if (activeMode == 1 && hasDestUtcOffset)
  {
    label = String(gWhere) + " Time";
  }
  else if (activeMode == 1 || activeMode == 2)
  {
    label = "UK Time";
  }
  else
  {
    label = "Countdown";
  }

  int16_t stripY = inDimClockMode ? 152 : 218;
  int16_t stripH = inDimClockMode ? 24 : (SCREEN_H - stripY);
  int16_t pillY  = inDimClockMode ? 3  : 2;
  int16_t pillH  = 20;

  TFT_eSprite bgSpr(&tft);
  bgSpr.setColorDepth(16);
  if (bgSpr.createSprite(SCREEN_W, stripH) == nullptr)
    return;

  if (inDimClockMode)
  {
    bgSpr.fillSprite(TFT_BLACK);
  }
  else
  {
    fillSpriteWithMaldivesSlice(bgSpr, stripY, stripH);
  }

  TFT_eSprite fgSpr(&tft);
  fgSpr.setColorDepth(8);
  if (fgSpr.createSprite(SCREEN_W, stripH) == nullptr)
  {
    bgSpr.deleteSprite();
    return;
  }
  fgSpr.fillSprite(TFT_BLACK);
  fgSpr.setFreeFont(nullptr);
  fgSpr.setTextFont(2);
  fgSpr.setTextSize(1);

  int16_t textW = fgSpr.textWidth(label, 2);
  int16_t pillW = textW + 26;
  int16_t pillX = (SCREEN_W - pillW) / 2;

  fgSpr.fillRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_NAVY);
  fgSpr.drawRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_DARKCYAN);
  fgSpr.fillCircle(pillX + 10, pillY + (pillH / 2), 3, TFT_CYAN);

  fgSpr.setTextDatum(ML_DATUM);
  fgSpr.setTextColor(TFT_WHITE, TFT_NAVY);
  fgSpr.drawString(label, pillX + 18, pillY + (pillH / 2), 2);
  fgSpr.setTextDatum(TL_DATUM);

  const uint8_t cardBgAlpha = 95;
  const uint8_t detailAlpha = 225;

  for (int16_t y = 0; y < stripH; y++)
  {
    for (int16_t x = 0; x < SCREEN_W; x++)
    {
      uint16_t fgPix = fgSpr.readPixel(x, y);
      if (fgPix != TFT_BLACK)
      {
        uint16_t bgPix = bgSpr.readPixel(x, y);
        uint8_t alpha = (fgPix <= 0x001F) ? cardBgAlpha : detailAlpha;
        bgSpr.drawPixel(x, y, tft.alphaBlend(alpha, fgPix, bgPix));
      }
    }
  }

  fgSpr.deleteSprite();
  bgSpr.pushSprite(0, stripY);
  bgSpr.deleteSprite();

  isClockModePillVisible = true;
  clockModePillShownMs = millis();
}

void cycleCountdownClockMode(bool isArrived)
{
  if (isArrived)
  {
    countdownClockMode = (countdownClockMode == 2) ? 1 : 2;
  }
  else
  {
    countdownClockMode = (countdownClockMode + 1) % 3;
    if (countdownClockMode == 1 && !hasDestUtcOffset)
    {
      countdownClockMode = 2;
    }
  }

  const int beeps[] = {784, 1047, 1319};
  playBeep(beeps[countdownClockMode], 45);
  showClockModePill(isArrived);
}


void notifyStartupCalibrationQueued()
{
  playBeep(1047, 60);
  tft.fillRect(10, 196, SCREEN_W - 20, 36, UI_BG);
  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_ACCENT, UI_BG);
  tft.drawString("Touch calibration queued...", SCREEN_W / 2, 214, 2);
  tft.setTextDatum(TL_DATUM);
}


// ============================================================================
// Setup & Loop
// ============================================================================

void setup()
{
  Serial.begin(115200);
  delay(150);
  Serial.printf("\n=== BOOTING FW v%s ===\n", FW_VERSION);

  // 1. Wake display & turn on backlight FIRST for instant visual feedback
  tft.init();
  initBacklightPWM();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);

  // Eliminate ILI9341 dark-slate panel shimmer (lock 70Hz refresh + tune VCOM)
  tft.startWrite();
  tft.writecommand(0xB1);
  tft.writedata(0x00);
  tft.writedata(0x1B);
  tft.writecommand(0xC5);
  tft.writedata(0x31);
  tft.writedata(0x3C);
  tft.writecommand(0xC7);
  tft.writedata(0xC0);
  tft.endWrite();

  purgeLegacyNvsNamespaces();  
  initHostname();
  initCpuTelemetry();
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setTxPower(WIFI_POWER_19_5dBm);
  WiFiMulti wifiMulti;
  String savedLabel = "";
  int savedWifiCount = loadSavedWifiSlots(wifiMulti, savedLabel);
  drawBootWelcomeScreen(savedLabel);

  // 2. Initialize audio & XPT2046 touchscreen
  LcarsAudio::begin(AZTOUCH_BEEPER);
  initTouchscreen();
  Serial.println("[BOOT] Touch initialized");

  // 3. Load & validate saved preferences
  readPreferences();
  LcarsAudio::setEnabled(gSoundEnabled);

  WiFiManager wifiManager;
  wifiManager.setDebugOutput(false);
  std::vector<const char *> wmMenu = {"wifi", "exit"};
  wifiManager.setMenu(wmMenu);
  wifiManager.setAPCallback(configModeCallback);
  wifiManager.setBreakAfterConfig(true);
  wifiManager.setConfigPortalTimeout(600);
  wifiManager.setConfigPortalBlocking(false);

  // 4. Connect to saved Wi-Fi networks (15s timeout) & poll for startup calibration tap
  bool triggerTouchCal = false;
  bool wifiConnected = false;
  if (savedWifiCount > 0)
  {
    WiFi.setHostname(otaHostname);
    unsigned long wifiStartMs = millis();
    unsigned long lastDotMs = 0;
    int dotStep = 0;

    while (WiFi.status() != WL_CONNECTED && (millis() - wifiStartMs < 15000UL))
    {
      wifiMulti.run(1500);
      if (!triggerTouchCal && touch.touched() && touch.getPoint().z > TOUCH_MIN_Z)
      {
        triggerTouchCal = true;
        notifyStartupCalibrationQueued();
      }
      unsigned long now = millis();
      if (now - lastDotMs >= 300UL)
      {
        lastDotMs = now;
        dotStep = (dotStep % 3) + 1;
        String dots = (dotStep == 1) ? "." : ((dotStep == 2) ? ".." : "...");
        updateBootStepRow(0, BOOT_STEP_ACTIVE, "Connecting to Wi-Fi" + dots, savedLabel);
      }
      delay(20);
    }
    wifiConnected = (WiFi.status() == WL_CONNECTED);
  }

  if (!wifiConnected)
  {
    Serial.println("[BOOT] Starting Wi-Fi setup hotspot...");
    WiFi.disconnect(true);
    delay(200);
    WiFi.mode(WIFI_AP_STA);

    if (!wifiManager.getConfigPortalActive())
    {
      wifiManager.startConfigPortal(otaHostname);
    }

    bool portalCancelled = false;
    bool timedOut = runNonBlockingPortal(wifiManager, 600000UL, &portalCancelled);
    wifiConnected = (WiFi.status() == WL_CONNECTED);

    if (!wifiConnected)
    {
      showScreenError("WI-FI ERROR",
                      timedOut ? "Setup portal timed out.\nRestarting in 5 seconds..."
                               : "Wi-Fi setup cancelled.\nRestarting in 5 seconds...",
                      true, 5000);
      ESP.restart();
    }

    saveWifiSlot(WiFi.SSID(), WiFi.psk());
  }

  wifiManager.setConfigPortalBlocking(true);
  updateBootStepRow(0, BOOT_STEP_DONE, "Connected to Wi-Fi", WiFi.SSID());

    // 4b. If a GitHub preset background is selected and not yet cached in flash, fetch it now
  if (strcmp(gBgSetting, "builtin") != 0 && strcmp(gBgSetting, "custom") != 0 && !gHasValidFlashBg)
  {
    if (downloadPresetBgToFlash(String(gBgSetting)))
    {
      loadCustomBgFromFlash();
    }
  }

  // 5. Start OTA & check for GitHub updates
  gMdnsOk = setupOTA();
  checkAndPromptFirmwareUpdate();

  // 6. Sync NTP time on the boot screen, falling back to HTTPS Date header if blocked
  configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "https://google.com");

  struct tm timeinfo;
  unsigned long ntpStartMs = millis();
  unsigned long lastNtpDotMs = 0;
  unsigned long lastHttpFallbackMs = 0;
  int ntpDotStep = 0;
  bool timeSynced = false;
  bool usedHttpFallback = false;

  while (!timeSynced)
  {
    otaServer.handleClient();

    if (!triggerTouchCal && touch.touched() && touch.getPoint().z > TOUCH_MIN_Z)
    {
      triggerTouchCal = true;
      notifyStartupCalibrationQueued();
    }

    if (getLocalTime(&timeinfo, 50) && (timeinfo.tm_year + 1900) >= 2024)
    {
      timeSynced = true;
      break;
    }

    unsigned long now = millis();

    if ((now - ntpStartMs >= 8000UL) && (now - lastHttpFallbackMs >= 8000UL))
    {
      lastHttpFallbackMs = now;
      updateBootStepRow(1, BOOT_STEP_WARN, "NTP blocked, trying HTTPS...", "Fetching web time");
      if (syncTimeFromHttpHeader() && getLocalTime(&timeinfo, 50) && (timeinfo.tm_year + 1900) >= 2024)
      {
        usedHttpFallback = true;
        timeSynced = true;
        break;
      }
      configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "https://google.com");
    }

    if (now - lastNtpDotMs >= 300UL)
    {
      lastNtpDotMs = now;
      ntpDotStep = (ntpDotStep % 3) + 1;
      String dots = (ntpDotStep == 1) ? "." : ((ntpDotStep == 2) ? ".." : "...");

      if (now - ntpStartMs < 8000UL)
      {
        updateBootStepRow(1, BOOT_STEP_ACTIVE, "Getting Internet time" + dots, "Syncing UK clock (GMT/BST)");
      }
      else
      {
        int waitSecs = (int)((now - ntpStartMs) / 1000UL);
        updateBootStepRow(1, BOOT_STEP_WARN, "Retrying time sync" + dots, "NTP + HTTPS (" + String(waitSecs) + "s)");
      }
    }
    delay(20);
  }

  gUsedHttpTimeFallback = usedHttpFallback;

  String timeReadyStr = (usedHttpFallback ? "HTTPS: " : "Synced: ") +
                        String(timeinfo.tm_hour < 10 ? "0" : "") + String(timeinfo.tm_hour) + ":" +
                        String(timeinfo.tm_min < 10 ? "0" : "") + String(timeinfo.tm_min) + ":" +
                        String(timeinfo.tm_sec < 10 ? "0" : "") + String(timeinfo.tm_sec);
  updateBootStepRow(1, BOOT_STEP_DONE, "Internet time synced", timeReadyStr);
  delay(650);

  if (triggerTouchCal)
  {
    runTouchCalibration();
  }

  tft.fillScreen(TFT_BLACK);

  // 7. Calculate target holiday timestamp
  struct tm holtimeinfo = {};
  holtimeinfo.tm_hour = atoi(gHour);
  holtimeinfo.tm_min = atoi(gMins);
  holtimeinfo.tm_mday = atoi(gDay);
  holtimeinfo.tm_mon = atoi(gMonth) - 1;
  holtimeinfo.tm_year = atoi(gYear) - 1900;
  holtimeinfo.tm_isdst = -1;
  rawhol = mktime(&holtimeinfo);

  if (rawhol == (time_t)-1)
  {
    showScreenError("DATE ERROR", "Could not parse holiday target date.\nPlease re-run setup.", true, 4000);
  }

  // 8. Render static UI elements & persistent sprites immediately
  initSprites();
  if (gF1ModeEnabled)
  {
    if (hasF1ScheduleLoaded())
      drawF1MainStatic();
    else
      drawF1SplashScreen();
  }
  else
  {
    displaySSIDAndWhen();
    drawStaticBackgroundImage();
    drawWhere(false);
    if (gWeatherEnabled)
    {
      drawWeatherBadge();
    }
  }

  lastWeatherFetchMs = millis();
  startBackgroundWeatherFetch();
  if (gF1ModeEnabled)
  {
    startBackgroundF1Fetch(true);
  }

  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();

  Serial.printf("=== SETUP COMPLETE (FW v%s) ===\n", FW_VERSION);
}

void loop()
{
  static time_t lastRenderedSec = 0;
  static bool blinkState = false;
  static unsigned long lastWifiCheckMs = 0;
  static unsigned long lastF1FetchMs = 0;
  static unsigned long lastF1SplashTickMs = 0;
  static bool firstLoopInit = true;
  static bool lastF1ModeState = false;

  if (firstLoopInit)
  {
    firstLoopInit = false;
    lastF1ModeState = gF1ModeEnabled;
    if (gF1ModeEnabled)
      lastF1FetchMs = millis();
  }

  unsigned long loopStartMs = millis();
  gLoopCount++;
  updateTelemetry();

  otaServer.handleClient();
  if (otaInProgress)
    return;

  LcarsAudio::update();
  updateF1Audio();

  if (WiFi.status() != WL_CONNECTED && (millis() - lastWifiCheckMs >= 30000UL))
  {
    lastWifiCheckMs = millis();
    WiFi.reconnect();
  }

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100))
  {
    delay(200);
    return;
  }

  time_t rawlocal = mktime(&timeinfo);
  time_t nowUtc = time(nullptr);
  double diffSecs = difftime(rawhol, rawlocal);
  bool isArrived = !gF1ModeEnabled && (diffSecs <= 0) && (rawlocal > 1700000000L);

  if (gF1ModeEnabled)
  {
    time_t targetEp = getSelectedF1TargetEpoch(nowUtc);
    if (targetEp > nowUtc)
      diffSecs = difftime(targetEp, nowUtc);
    else
      diffSecs = 0;
  }

  uint16_t tx, ty;
  bool touching = getTouchPixel(tx, ty);
  bool freshTap = touching && !touchWasDown;
  touchWasDown = touching;

  if (freshTap)
  {
    gTotalTaps++;
    lastInteractionMillis = millis();
    lastBacklightBoostMs = millis();
  }

  if (isClockModePillVisible && (millis() - clockModePillShownMs >= CLOCK_MODE_PILL_MS))
  {
    if (!gF1ModeEnabled && !isWeatherPopupOpen)
      hideClockModePill();
    else
      isClockModePillVisible = false;
  }

  if (isForecastPillVisible && (millis() - forecastPillShownMs >= 2500UL))
  {
    if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen)
      hideForecastPill();
    else
      isForecastPillVisible = false;
  }

  if (pendingCloudOtaUrl.length() > 0)
  {
    String url = pendingCloudOtaUrl;
    pendingCloudOtaUrl = "";
    triggerCloudOTAFromWeb(url);
  }

  if (gSettingsUpdatedRedraw)
  {
    gSettingsUpdatedRedraw = false;
    lastInteractionMillis = millis();
    lastBacklightBoostMs = millis();
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    isWeatherPopupOpen = false;
    inDimClockMode = false;

    LcarsAudio::beepConfirm();
    initSprites();

    if (gF1ModeEnabled)
    {
      if (hasF1ScheduleLoaded())
        drawF1MainStatic();
      else
        drawF1SplashScreen();
    }
    else
    {
      tft.fillScreen(TFT_BLACK);
      displaySSIDAndWhen();
      drawStaticBackgroundImage();
      drawWhere(isArrived);
      if (gWeatherEnabled)
      {
        drawWeatherBadge();
      }
    }
    lastRenderedSec = 0;
  }

  updateAutoBacklight(isArrived);

  // Background F1 schedule refresh when F1 Mode is enabled
  if (gF1ModeEnabled)
  {
    if (!lastF1ModeState)
    {
      gSelectedF1Round = -1;
      if (hasF1ScheduleLoaded())
        drawF1MainStatic();
      else
        drawF1SplashScreen();
      lastRenderedSec = 0;
    }

    if (f1FetchInProgress && !gF1MainScreenDrawn && !inDimClockMode &&
        (millis() - lastF1SplashTickMs >= 250UL))
    {
      lastF1SplashTickMs = millis();
      updateF1SplashProgress();
    }

    extern bool hasF1CalendarLoaded();
    bool calReady = hasF1CalendarLoaded();
    unsigned long f1Interval = calReady ? WEATHER_INTERVAL_MS : 10000UL;
    if (!lastF1ModeState || (!f1FetchInProgress && (lastF1FetchMs == 0 || (millis() - lastF1FetchMs >= f1Interval))))
    {
      lastF1FetchMs = millis();
      if (!calReady)
      {
        topTimeSprite.deleteSprite();
        countdownFgSprite.deleteSprite();
      }
      startBackgroundF1Fetch(true);
    }

    if (f1ReadyToDraw)
    {
      f1ReadyToDraw = false;
      initSprites();
      static bool testedF1AudioOnce = false;
      if (hasF1ScheduleLoaded())
      {
        if (!testedF1AudioOnce)
        {
          testedF1AudioOnce = true;
          playF1StartingLightsSequence();
        }
        if (!inDimClockMode)
        {
          drawF1MainStatic();
          lastRenderedSec = 0;
        }
      }
      else if (!inDimClockMode)
      {
        drawF1SplashScreen();
      }
    }
  }
  else if (lastF1ModeState)
  {
    if (!inDimClockMode)
    {
      tft.fillScreen(TFT_BLACK);
      displaySSIDAndWhen();
      drawStaticBackgroundImage();
      drawWhere(isArrived);
      drawWeatherBadge();
      lastRenderedSec = 0;
    }
  }
  lastF1ModeState = gF1ModeEnabled;
  // Non-blocking Core 0 weather fetch
  unsigned long wxInterval = (weatherTempStr.length() == 0 && !weatherGeoFailed) ? 120000UL : WEATHER_INTERVAL_MS;
  if (!weatherFetchInProgress && (millis() - lastWeatherFetchMs >= wxInterval))
  {
    lastWeatherFetchMs = millis();
    startBackgroundWeatherFetch();
  }

  if (weatherReadyToDraw)
  {
    weatherReadyToDraw = false;
    if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen)
    {
      drawWeatherBadge();
    }
  }

  if (inDimClockMode && freshTap)
  {
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    if (gF1ModeEnabled)
      gSelectedF1Round = -1;
    wakeFromDimClockMode(isArrived);
    lastRenderedSec = 0;
    freshTap = false;
  }

  if (isWeatherPopupOpen && (millis() - weatherPopupOpenedMs >= 15000UL))
  {
    closeWeatherDetailPopup(isArrived);
    lastRenderedSec = 0;
  }

  if (freshTap && !inDimClockMode && !isWeatherPopupOpen && ty <= 40)
  {
    if (tx <= 45)
    {
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      openWifiSetupDirect(isArrived);
      lastRenderedSec = 0;
      return;
    }
    else if (tx >= 230)
    {
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      playBeep(880, 60);
      openInAppSetup();
      if (gF1ModeEnabled)
      {
        gSelectedF1Round = -1;
        if (hasF1ScheduleLoaded())
          drawF1MainStatic();
        else
          drawF1SplashScreen();
      }
      lastRenderedSec = 0;
      return;
    }
  }

  if (freshTap && !inDimClockMode)
  {
    if (gF1ModeEnabled && ty >= 110 && ty <= 162 && hasF1ScheduleLoaded())
    {
      int delta = 0;
      if (tx <= 46)
        delta = -1;
      else if (tx >= 274)
        delta = 1;

      if (delta != 0 && stepSelectedF1Round(delta))
      {
        playBeep((delta < 0) ? 880 : 1047, 40);

        time_t targetEp = getSelectedF1TargetEpoch(nowUtc);
        double newDiff = (targetEp > nowUtc) ? difftime(targetEp, nowUtc) : 0.0;
        int totalSecs = (int)newDiff;
        int dDays  = totalSecs / 86400;
        int dHours = (totalSecs % 86400) / 3600;
        int dMins  = (totalSecs % 3600) / 60;
        int rSecs  = totalSecs % 60;

        drawF1MainCountdown(dDays, dHours, dMins, rSecs, blinkState, rawlocal);
        drawF1RoundPanel();
        lastRenderedSec = rawlocal;
        freshTap = false;
      }
    }
    else if (gF1ModeEnabled && ty >= 166 && ty <= 236 && hasF1ScheduleLoaded())
    {
      playBeep(1047, 50);
      openF1HubScreen();
      if (gF1ModeEnabled)
      {
        drawF1MainStatic();
      }
      else
      {
        tft.fillScreen(TFT_BLACK);
        displaySSIDAndWhen();
        drawStaticBackgroundImage();
        drawWhere(isArrived);
        drawWeatherBadge();
      }
      lastInteractionMillis = millis();
      lastBacklightBoostMs = millis();
      lastRenderedSec = 0;
      freshTap = false;
    }
    else if (!gF1ModeEnabled && handleWeatherForecastTouch(tx, ty))
    {
      if (isWeatherPopupOpen)
        isClockModePillVisible = false;
      else
        hideClockModePill();
      playBeep(880, 45);
      lastRenderedSec = 0;
      freshTap = false;
    }
  }

  if (!gF1ModeEnabled && freshTap && !inDimClockMode && !isWeatherPopupOpen &&
      ty >= COUNTDOWN_Y && ty <= (COUNTDOWN_Y + COUNTDOWN_H))
  {
    cycleCountdownClockMode(isArrived);
    lastRenderedSec = 0;
  }

  if (rawlocal != lastRenderedSec)
  {
    lastRenderedSec = rawlocal;
    blinkState = !blinkState;

    if (isArrived)
    {
      diffSecs = 0;

      if (!holidayCelebrated)
      {
        holidayCelebrated = true;
        isClockModePillVisible = false;
        isForecastPillVisible = false;
        isWeatherPopupOpen = false;
        if (inDimClockMode)
          wakeFromDimClockMode(true);
        else
        {
          drawWhere(true);
          drawWeatherBadge();
        }
        playHolidayFanfare();
      }
    }

    int totalSecs = (int)diffSecs;
    int diffDays = totalSecs / 86400;
    int diffHours = (totalSecs % 86400) / 3600;
    int diffMins = (totalSecs % 3600) / 60;
    int remSecs = totalSecs % 60;

    if (gF1ModeEnabled && !inDimClockMode)
    {
      if (hasF1ScheduleLoaded() && gF1MainScreenDrawn)
      {
        drawF1MainCountdown(diffDays, diffHours, diffMins, remSecs, blinkState, rawlocal);
      }
    }
    else if (!isWeatherPopupOpen)
    {
      drawCountdownLeft(diffDays, diffHours, diffMins, remSecs, blinkState, isArrived, rawlocal);
    }

    if (!gF1ModeEnabled && !inDimClockMode)
    {
      displayCurrentTimeSprite(rawlocal);
    }
  }

  uint32_t elapsedMs = millis() - loopStartMs;
  if (elapsedMs > gMaxLoopMs)
  {
    gMaxLoopMs = elapsedMs;
  }

  delay(25);
}
