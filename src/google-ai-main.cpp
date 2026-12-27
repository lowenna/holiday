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
#include "gpiopins.h"

SET_LOOP_TASK_STACK_SIZE(16384);


char otaHostname[24];
WebServer otaServer(80);
bool otaInProgress = false;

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
constexpr uint16_t UI_BG         = 0x0000; // Deep black canvas
constexpr uint16_t UI_CARD       = 0x18E3; // Elevated dark slate card
constexpr uint16_t UI_CARD_ALT   = 0x10A2; // Subtle recessed container
constexpr uint16_t UI_BORDER     = 0x39E7; // Crisp slate hairline border
constexpr uint16_t UI_ACCENT     = 0x067F; // Modern sky-cyan accent
constexpr uint16_t UI_ACCENT_DK  = 0x02B0; // Deep cyan button fill
constexpr uint16_t UI_SUCCESS    = 0x07E8; // Vibrant mint-green
constexpr uint16_t UI_SUCCESS_DK = 0x0386; // Deep emerald button fill
constexpr uint16_t UI_DANGER     = 0xF986; // Soft coral-red
constexpr uint16_t UI_DANGER_DK  = 0x6000; // Deep crimson button fill
constexpr uint16_t UI_TEXT_MUTED = 0x9CD3; // Muted cool grey for secondary labels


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
String pendingCloudOtaUrl = "";
bool gUsedHttpTimeFallback = false;

time_t rawhol = 0;

// ============================================================================
// Error & Status Reporting
// ============================================================================
void showScreenError(const char *title, const char *detail, bool fullScreen = true, unsigned long pauseMs = 3000)
{
  Serial.printf("[ERROR] %s: %s\n", title, detail);

  if (fullScreen)
  {
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(0, 0, SCREEN_W, 24, TFT_RED);
    tft.setTextColor(TFT_WHITE, TFT_RED);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(title, SCREEN_W / 2, 12, 2);

    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setTextDatum(TL_DATUM);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setCursor(8, 36);
    tft.println(detail);
  }
  else
  {
    topTimeSprite.fillSprite(TFT_RED);
    topTimeSprite.setTextColor(TFT_WHITE, TFT_RED);
    topTimeSprite.drawCentreString(detail, SCREEN_W / 2, 0, 2);
    topTimeSprite.pushSprite(0, 0);
  }

  if (pauseMs > 0)
  {
    delay(pauseMs);
  }
}

// Forward declarations for functions defined later in this file
extern char gBgSetting[48];
extern uint8_t *gCustomBgBuf;
extern size_t gCustomBgLen;
bool loadCustomBgFromFlash();
bool downloadPresetBgToFlash(const String &fileName);
bool isValidDateTime(int hour, int mins, int day, int month, int year);
void writePreferences(String hour, String mins, String day, String month, String year, String where);
void displaySSIDAndWhen();
void drawStaticBackgroundImage();
void drawWhere(bool isArrived);
void drawOtaProgressScreen(const char *statusText, int percent);
void drawModernHeader(const char *title, const char *badgeText = nullptr);
void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH);

void handleOTAUpload()
{
  static size_t otaExpectedSize = 0;
  static int lastOtaPct = -1;

  HTTPUpload &upload = otaServer.upload();
  if (upload.status == UPLOAD_FILE_START)
  {
    Serial.printf("OTA Update Start: %s\n", upload.filename.c_str());
    otaInProgress = false; // Force drawOtaProgressScreen to draw the header & card
    lastOtaPct = -1;

    if (otaServer.hasArg("size"))
    {
      otaExpectedSize = (size_t)otaServer.arg("size").toInt();
    }
    else if (otaServer.hasHeader("Content-Length"))
    {
      otaExpectedSize = (size_t)otaServer.header("Content-Length").toInt();
    }
    else
    {
      otaExpectedSize = 0;
    }

    drawOtaProgressScreen("Uploading firmware...", 0);
    if (!Update.begin(otaExpectedSize > 0 ? otaExpectedSize : UPDATE_SIZE_UNKNOWN))
    {
      Update.printError(Serial);
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE)
  {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
    {
      Update.printError(Serial);
    }
    else if (otaExpectedSize > 0)
    {
      int pct = (int)min(99UL, (unsigned long)((upload.totalSize * 100UL) / otaExpectedSize));
      if (pct != lastOtaPct)
      {
        lastOtaPct = pct;
        drawOtaProgressScreen("Updating...", pct);
      }
    }
  }
  else if (upload.status == UPLOAD_FILE_END)
  {
    if (Update.end(true))
    {
      Serial.printf("OTA Update Success: %u bytes\n", upload.totalSize);
      drawOtaProgressScreen("Update complete! Rebooting...", 100);
    }
    else
    {
      Update.printError(Serial);
      otaInProgress = false;
      showScreenError("OTA FAILED", "Firmware flash failed!", true, 3000);
    }
  }
  else if (upload.status == UPLOAD_FILE_ABORTED)
  {
    Update.end();
    otaInProgress = false;
    Serial.println("OTA Update Aborted");
  }
}

void handleBgUpload()
{
  static File bgUploadFile;
  static bool bgUploadOk = false;

  HTTPUpload &upload = otaServer.upload();
  if (upload.status == UPLOAD_FILE_START)
  {
    bgUploadOk = false;
    if (LittleFS.begin(true))
    {
      bgUploadFile = LittleFS.open("/bg.jpg", "w");
      if (bgUploadFile)
      {
        bgUploadOk = true;
        Serial.println("[BG] Receiving custom /bg.jpg upload...");
      }
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE)
  {
    if (bgUploadOk && bgUploadFile)
    {
      if (bgUploadFile.write(upload.buf, upload.currentSize) != upload.currentSize)
      {
        bgUploadOk = false;
      }
    }
  }
  else if (upload.status == UPLOAD_FILE_END)
  {
    if (bgUploadFile)
    {
      bgUploadFile.close();
    }
    if (!bgUploadOk || upload.totalSize < 512 || upload.totalSize > 65536)
    {
      LittleFS.remove("/bg.jpg");
      Serial.printf("[BG] Upload rejected (size=%u)\n", (unsigned)upload.totalSize);
    }
    else
    {
      Serial.printf("[BG] Saved custom /bg.jpg (%u bytes)\n", (unsigned)upload.totalSize);
    }
  }
  else if (upload.status == UPLOAD_FILE_ABORTED)
  {
    if (bgUploadFile)
    {
      bgUploadFile.close();
    }
    LittleFS.remove("/bg.jpg");
  }
}


constexpr uint8_t BL_PWM_CHANNEL = 6;          // Channel 6 (Timer 3) avoids collision with tone() on Channel 0
constexpr uint8_t BL_BRIGHT_DAY = 0;           // Active-LOW: 0 = 100% full brightness
constexpr uint8_t BL_BRIGHT_NIGHT = 170;       // Active-LOW: 195 = ~24% dim mode, ~25 less per 10% more brightness
constexpr unsigned long BL_BOOST_MS = 15000UL; // Hold full brightness for 15s after touch
constexpr unsigned long BL_FADE_MS = 30000UL;  // Fade gradually over 30 seconds

uint8_t currentBacklightLevel = BL_BRIGHT_DAY;
bool inDimClockMode = false;
long getEffectiveDestOffsetSec()
{
  return destUtcOffsetSec + (gIslandPlusOne ? 3600L : 0L);
}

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

void clearUserNvsNamespace(const String &ns)
{
  if (ns == "wifi_networks")
  {
    if (prefs.begin("wifi_networks", false))
    {
      prefs.clear();
      prefs.end();
    }
    if (prefs.begin("wifi5", false))
    {
      prefs.clear();
      prefs.end();
    }
    WiFi.disconnect(true, true);
    return;
  }

  if (prefs.begin(ns.c_str(), false))
  {
    prefs.clear();
    prefs.end();
  }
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


char gBgSetting[48] = "builtin";
uint8_t *gCustomBgBuf = nullptr;
size_t gCustomBgLen = 0;
static bool gHasValidFlashBg = false;

void freeCustomBgBuffer()
{
  if (gCustomBgBuf != nullptr)
  {
    free(gCustomBgBuf);
    gCustomBgBuf = nullptr;
  }
  gCustomBgLen = 0;
}

bool loadCustomBgFromFlash()
{
  freeCustomBgBuffer();
  gHasValidFlashBg = false;

  if (!LittleFS.begin(true))
  {
    Serial.println("[BG] LittleFS mount failed");
    return false;
  }

  if (strcmp(gBgSetting, "builtin") == 0 || !LittleFS.exists("/bg.jpg"))
  {
    return false;
  }

  File f = LittleFS.open("/bg.jpg", "r");
  if (!f)
    return false;

  size_t sz = f.size();
  uint8_t hdr[2] = {0, 0};
  size_t n = f.read(hdr, 2);
  f.close();

  if (sz < 512 || sz > 65536 || n != 2 || hdr[0] != 0xFF || hdr[1] != 0xD8)
  {
    Serial.printf("[BG] Invalid /bg.jpg (size=%u)\n", (unsigned)sz);
    return false;
  }

  gHasValidFlashBg = true;
  Serial.printf("[BG] Verified flash /bg.jpg (%u bytes, 0 RAM used)\n", (unsigned)sz);
  return true;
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

void clearAllUserNvs()
{
  const char *userNamespaces[] = {
      "hol", "geo", "wifi5",
      "holiday", "location", "display", "touch", "geocode", "wifi_networks"};
  for (const char *ns : userNamespaces)
  {
    if (prefs.begin(ns, false))
    {
      prefs.clear();
      prefs.end();
    }
  }
  WiFi.disconnect(true, true);
}

String buildNvsJson()
{
  String out = "[";
  bool first = true;
  nvs_iterator_t it = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY);

  while (it != nullptr)
  {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);

    String ns = String(info.namespace_name);
    String key = String(info.key);
    String valStr = "";

    bool isSecret = ((ns == "wifi_networks" && key.startsWith("password_")) ||
                     (ns == "wifi5" && key.startsWith("p")) ||
                     (ns == "nvs.net80211" && key.indexOf("pswd") >= 0));

    if (isSecret)
    {
      valStr = "••••••••";
    }
    else
    {
      nvs_handle_t h;
      if (nvs_open(info.namespace_name, NVS_READONLY, &h) == ESP_OK)
      {
        if (info.type == NVS_TYPE_STR)
        {
          size_t len = 0;
          if (nvs_get_str(h, info.key, nullptr, &len) == ESP_OK && len > 0 && len <= 128)
          {
            char buf[130];
            if (nvs_get_str(h, info.key, buf, &len) == ESP_OK)
              valStr = "\"" + String(buf) + "\"";
          }
          else
          {
            valStr = "(str)";
          }
        }
        else if (info.type == NVS_TYPE_U8)
        {
          uint8_t v = 0;
          nvs_get_u8(h, info.key, &v);
          bool isBoolNs = (ns == "holiday" || ns == "display");
          valStr = isBoolNs ? (v ? "true" : "false") : String(v);
        }
        else if (info.type == NVS_TYPE_I32)
        {
          int32_t v = 0;
          nvs_get_i32(h, info.key, &v);
          valStr = String(v);
        }
        else if (info.type == NVS_TYPE_U32)
        {
          uint32_t v = 0;
          nvs_get_u32(h, info.key, &v);
          valStr = String(v);
        }
        else if (info.type == NVS_TYPE_BLOB)
        {
          size_t bLen = 0;
          nvs_get_blob(h, info.key, nullptr, &bLen);
          if (bLen == 4 && ns == "geocode" && (key.endsWith("_latitude") || key.endsWith("_longitude")))
          {
            float fVal = 0.0f;
            size_t fSize = sizeof(float);
            if (nvs_get_blob(h, info.key, &fVal, &fSize) == ESP_OK)
              valStr = String(fVal, 4);
            else
              valStr = "float (4B)";
          }
          else
          {
            valStr = "blob (" + String(bLen) + "B)";
          }
        }
        else
        {
          valStr = "type " + String((int)info.type);
        }
        nvs_close(h);
      }
    }

    ns.replace("\\", "\\\\"); ns.replace("\"", "\\\"");
    key.replace("\\", "\\\\"); key.replace("\"", "\\\"");
    valStr.replace("\\", "\\\\"); valStr.replace("\"", "\\\"");

    if (!first) out += ",";
    first = false;
    out += "{\"ns\":\"" + ns + "\",\"k\":\"" + key + "\",\"v\":\"" + valStr + "\"}";

    it = nvs_entry_next(it);
  }

  out += "]";
  return out;
}

volatile bool gScreenCaptureBusy = false;

void handleScreenBmp()
{
  if (gScreenCaptureBusy || otaInProgress)
  {
    otaServer.send(503, "text/plain", "Busy");
    return;
  }

  WiFiClient client = otaServer.client();
  if (!client || !client.connected())
    return;

  gScreenCaptureBusy = true;
  client.setNoDelay(true);
  client.setTimeout(2);

  constexpr uint16_t W = SCREEN_W;        // 320
  constexpr uint16_t H = SCREEN_H;        // 240
  constexpr uint16_t CHUNK_ROWS = 16;     // 15 chunks of 15,360 bytes
  constexpr uint32_t rowBytes = W * 3;
  constexpr uint32_t imageSize = rowBytes * H;
  constexpr uint32_t fileSize = 54 + imageSize;

  uint8_t *chunkBuf = (uint8_t *)malloc(rowBytes * CHUNK_ROWS);
  if (!chunkBuf)
  {
    gScreenCaptureBusy = false;
    otaServer.send(503, "text/plain", "Busy");
    return;
  }

  client.print(
      "HTTP/1.1 200 OK\r\n"
      "Content-Type: image/bmp\r\n"
      "Cache-Control: no-store, no-cache, must-revalidate\r\n"
      "Connection: close\r\n"
      "Content-Length: " + String(fileSize) + "\r\n\r\n");

  uint8_t bmpHeader[54] = {
      'B', 'M',
      (uint8_t)(fileSize), (uint8_t)(fileSize >> 8), (uint8_t)(fileSize >> 16), (uint8_t)(fileSize >> 24),
      0, 0, 0, 0,
      54, 0, 0, 0,
      40, 0, 0, 0,
      (uint8_t)(W), (uint8_t)(W >> 8), 0, 0,
      (uint8_t)(-H), (uint8_t)((-H) >> 8), (uint8_t)((-H) >> 16), (uint8_t)((-H) >> 24),
      1, 0,
      24, 0,
      0, 0, 0, 0,
      (uint8_t)(imageSize), (uint8_t)(imageSize >> 8), (uint8_t)(imageSize >> 16), (uint8_t)(imageSize >> 24),
      0x13, 0x0B, 0, 0,
      0x13, 0x0B, 0, 0,
      0, 0, 0, 0,
      0, 0, 0, 0};

  client.write(bmpHeader, sizeof(bmpHeader));

  for (uint16_t y = 0; y < H; y += CHUNK_ROWS)
  {
    if (!client.connected())
      break;

    uint16_t rows = min((uint16_t)CHUNK_ROWS, (uint16_t)(H - y));
    uint32_t bytesToSend = rows * rowBytes;

    tft.readRectRGB(0, y, W, rows, chunkBuf);

    for (uint32_t i = 0; i < bytesToSend; i += 3)
    {
      uint8_t tmp = chunkBuf[i];
      chunkBuf[i] = chunkBuf[i + 2];
      chunkBuf[i + 2] = tmp;
    }

    size_t sent = client.write(chunkBuf, bytesToSend);
    if (sent != bytesToSend)
      break;

    yield();
  }

  free(chunkBuf);

  // Restore full-duplex SPI_DOUTDIN register state wiped by TFT_eSPI::readRectRGB()
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(AZTOUCH_TOUCH_CS, HIGH);
  SPI.end();
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, AZTOUCH_TOUCH_CS);
  touch.begin();
  touch.setRotation(1);

  touchWasDown = false;
  gScreenCaptureBusy = false;
}

char gClockHex[8] = "#06143a";
uint16_t gClockColor565 = TFT_NAVY;
bool gClockColorIsBright = false;

void setClockColorFromHex(const String &hexIn)
{
  String h = hexIn;
  h.trim();
  if (!h.startsWith("#") || h.length() != 7)
  {
    h = "#06143a";
  }
  strlcpy(gClockHex, h.c_str(), sizeof(gClockHex));

  uint32_t rgb = (uint32_t)strtoul(h.c_str() + 1, nullptr, 16);
  uint8_t r = (rgb >> 16) & 0xFF;
  uint8_t g = (rgb >> 8) & 0xFF;
  uint8_t b = rgb & 0xFF;

  gClockColor565 = tft.color565(r, g, b);
  int brightness = ((int)r * 299 + (int)g * 587 + (int)b * 114) / 1000;
  gClockColorIsBright = (brightness > 140);
}



volatile bool gSettingsUpdatedRedraw = false;
volatile bool gVirtualTapPending = false;
volatile uint16_t gVirtualTapX = 0;
volatile uint16_t gVirtualTapY = 0;

bool setupOTA()
{
  bool mdnsOk = MDNS.begin(otaHostname);
  if (mdnsOk)
  {
    MDNS.addService("http", "tcp", 80);
  }

  const char *headerKeys[] = {"Content-Length"};
  otaServer.collectHeaders(headerKeys, 1);

  otaServer.on("/", HTTP_GET, []()
               { otaServer.send_P(200, "text/html", OTA_PAGE_HTML); });

  otaServer.on("/screen.bmp", HTTP_GET, handleScreenBmp);

  otaServer.on("/tap", HTTP_POST, []()
               {
    if (!otaServer.hasArg("x") || !otaServer.hasArg("y"))
    {
      otaServer.send(400, "text/plain", "Missing x or y");
      return;
    }
    int tx = constrain(otaServer.arg("x").toInt(), 0, SCREEN_W - 1);
    int ty = constrain(otaServer.arg("y").toInt(), 0, SCREEN_H - 1);
    gVirtualTapX = (uint16_t)tx;
    gVirtualTapY = (uint16_t)ty;
    gVirtualTapPending = true;
    otaServer.send(200, "text/plain", "OK"); });

  otaServer.on("/uploadbg", HTTP_POST, []()
               { otaServer.send(200, "text/plain", "OK"); }, handleBgUpload);

  otaServer.on("/bg.jpg", HTTP_GET, []()
               {
    bool forceBuiltin = otaServer.hasArg("builtin") && otaServer.arg("builtin") == "1";
    bool forceFs = otaServer.hasArg("fs") && otaServer.arg("fs") == "1";

    if (forceFs)
    {
      if (LittleFS.begin(true) && LittleFS.exists("/bg.jpg"))
      {
        File f = LittleFS.open("/bg.jpg", "r");
        if (f && f.size() >= 512)
        {
          otaServer.streamFile(f, "image/jpeg");
          f.close();
          return;
        }
        if (f)
          f.close();
      }
      otaServer.send(404, "text/plain", "No custom background in LittleFS");
      return;
    }

    if (!forceBuiltin && strcmp(gBgSetting, "builtin") != 0 && LittleFS.begin(true) && LittleFS.exists("/bg.jpg"))
    {
      File f = LittleFS.open("/bg.jpg", "r");
      if (f)
      {
        otaServer.streamFile(f, "image/jpeg");
        f.close();
        return;
      }
    }
    otaServer.send_P(200, "image/jpeg", (const char *)maldives__esp32__jpg, sizeof(maldives__esp32__jpg)); });

  otaServer.on("/sysinfo", HTTP_GET, []()
               {
    unsigned long upSec = millis() / 1000UL;
    unsigned long upDays = upSec / 86400UL;
    unsigned long upHrs = (upSec % 86400UL) / 3600UL;
    unsigned long upMins = (upSec % 3600UL) / 60UL;
    unsigned long upRemSec = upSec % 60UL;

    char upBuf[32];
    if (upDays > 0)
      snprintf(upBuf, sizeof(upBuf), "%lud %02luh %02lum %02lus", upDays, upHrs, upMins, upRemSec);
    else
      snprintf(upBuf, sizeof(upBuf), "%02luh %02lum %02lus", upHrs, upMins, upRemSec);

    uint32_t heapTotal = ESP.getHeapSize();
    uint32_t heapFree = ESP.getFreeHeap();
    uint32_t heapUsed = (heapTotal >= heapFree) ? (heapTotal - heapFree) : 0;
    uint32_t heapMinFree = ESP.getMinFreeHeap();
    uint32_t heapMaxAlloc = ESP.getMaxAllocHeap();

    uint32_t sketchSize = ESP.getSketchSize();
    uint32_t freeSketch = ESP.getFreeSketchSpace();
    uint32_t flashSize = ESP.getFlashChipSize();
    uint32_t fsTotal = LittleFS.begin(true) ? (uint32_t)LittleFS.totalBytes() : 0;
    uint32_t fsUsed = (fsTotal > 0) ? (uint32_t)LittleFS.usedBytes() : 0;

    prefs.begin("holiday", true);
    size_t nvsFree = prefs.freeEntries();
    prefs.end();
    float chipTempC = temperatureRead();
    if (isnan(chipTempC) || isinf(chipTempC))
      chipTempC = 0.0f;

    int brightnessPct = (int)roundf(((255.0f - (float)currentBacklightLevel) / 255.0f) * 100.0f);
    String screenMode = inDimClockMode ? "Dim Clock Only" : ("Active (" + String(brightnessPct) + "%)");

    String lastTouchStr = (gLastTouchX >= 0)
                              ? (String(gLastTouchX) + "," + String(gLastTouchY) + "," + String(gLastTouchZ))
                              : "None";

    esp_chip_info_t chipInfo;
    esp_chip_info(&chipInfo);
    String featStr = String(chipInfo.cores) + "C";
    if (chipInfo.features & CHIP_FEATURE_WIFI_BGN) featStr += "/WiFi";
    if (chipInfo.features & CHIP_FEATURE_BT) featStr += "/BT";
    if (chipInfo.features & CHIP_FEATURE_BLE) featStr += "/BLE";

    const esp_partition_t *runningPart = esp_ota_get_running_partition();
    const char *otaPartLabel = runningPart ? runningPart->label : "unknown";

    FlashMode_t fMode = ESP.getFlashChipMode();
    const char *flashModeStr = (fMode == FM_QIO) ? "QIO" : (fMode == FM_QOUT) ? "QOUT" : (fMode == FM_DIO) ? "DIO" : "DOUT";

    String coordsStr = "Not geocoded";
    if (hasCachedCoords)
    {
      char cBuf[32];
      snprintf(cBuf, sizeof(cBuf), "%.4f, %.4f", cachedLat, cachedLon);
      coordsStr = String(cBuf);
    }

    String tzOffsetStr = "Unknown";
    if (hasDestUtcOffset)
    {
      long effSec = getEffectiveDestOffsetSec();
      char sign = (effSec >= 0) ? '+' : '-';
      long absSec = labs(effSec);
      char tzBuf[24];
      snprintf(tzBuf, sizeof(tzBuf), "UTC%c%ld:%02ld%s", sign, absSec / 3600L, (absSec % 3600L) / 60L,
               gIslandPlusOne ? " (+1h)" : "");
      tzOffsetStr = String(tzBuf);
    }
    String wxAgeStr = "Disabled";
    if (gWeatherEnabled)
    {
      if (lastWeatherFetchMs == 0)
        wxAgeStr = "Pending";
      else
      {
        unsigned long wxMinsAgo = (millis() - lastWeatherFetchMs) / 60000UL;
        wxAgeStr = (wxMinsAgo == 0) ? "Just now" : (String(wxMinsAgo) + "m ago");
      }
    }

    char dateBuf[16], timeBuf[16];
    snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", atoi(gYear), atoi(gMonth), atoi(gDay));
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", atoi(gHour), atoi(gMins));

    String safeHome = String(gHomeWhere);
    safeHome.replace("\\", "\\\\");
    safeHome.replace("\"", "\\\"");

    String safeWhere = String(gWhere);
    safeWhere.replace("\\", "\\\\");
    safeWhere.replace("\"", "\\\"");

    String safeBg = String(gBgSetting);
    safeBg.replace("\\", "\\\\");
    safeBg.replace("\"", "\\\"");

    String json;
    json.reserve(1720);
    json = "{";
    json += "\"cpu0\":" + String(gCpu0LoadPct) + ",";
    json += "\"cpu1\":" + String(gCpu1LoadPct) + ",";
    json += "\"loopHz\":" + String(gLoopHz) + ",";
    json += "\"maxLoopMs\":" + String(gMaxLoopMs) + ",";
    json += "\"screenMode\":\"" + screenMode + "\",";
    json += "\"lastTouch\":\"" + lastTouchStr + "\",";
    json += "\"taps\":" + String(gTotalTaps) + ",";
    json += "\"fw\":\"" + String(FW_VERSION) + "\",";
    json += "\"sdk\":\"" + String(ESP.getSdkVersion()) + "\",";
    json += "\"hostname\":\"" + String(otaHostname) + ".local\",";
    json += "\"uptime\":\"" + String(upBuf) + "\",";
    json += "\"chipModel\":\"" + String(ESP.getChipModel()) + " (Rev " + String(ESP.getChipRevision()) + ")\",";
    json += "\"features\":\"" + featStr + "\",";
    json += "\"cpuMhz\":" + String(ESP.getCpuFreqMHz()) + ",";
    json += "\"xtalMhz\":" + String(getXtalFrequencyMhz()) + ",";
    json += "\"chipTemp\":" + String(chipTempC, 1) + ",";
    json += "\"otaPart\":\"" + String(otaPartLabel) + "\",";
    json += "\"flashMode\":\"" + String(flashModeStr) + "\",";
    json += "\"heapTotal\":" + String(heapTotal) + ",";
    json += "\"heapUsed\":" + String(heapUsed) + ",";
    json += "\"heapFree\":" + String(heapFree) + ",";
    json += "\"heapMinFree\":" + String(heapMinFree) + ",";
    json += "\"heapMaxAlloc\":" + String(heapMaxAlloc) + ",";
    json += "\"flashSize\":" + String(flashSize) + ",";
    json += "\"flashMhz\":" + String(ESP.getFlashChipSpeed() / 1000000UL) + ",";
    json += "\"sketchSize\":" + String(sketchSize) + ",";
    json += "\"freeSketch\":" + String(freeSketch) + ",";
    json += "\"fsTotal\":" + String(fsTotal) + ",";
    json += "\"fsUsed\":" + String(fsUsed) + ",";
    json += "\"nvsFree\":" + String(nvsFree) + ",";
    json += "\"ssid\":\"" + WiFi.SSID() + "\",";
    json += "\"rssi\":" + String(WiFi.RSSI()) + ",";
    json += "\"channel\":" + String(WiFi.channel()) + ",";
    json += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
    json += "\"gateway\":\"" + WiFi.gatewayIP().toString() + "\",";
    json += "\"dns\":\"" + WiFi.dnsIP().toString() + "\",";
    json += "\"mac\":\"" + WiFi.macAddress() + "\",";
    json += "\"resetReason\":" + String((int)esp_reset_reason()) + ",";
    json += "\"timeSync\":\"" + String(gUsedHttpTimeFallback ? "HTTPS Date Header" : "UDP NTP") + "\",";
    json += "\"coords\":\"" + coordsStr + "\",";
    json += "\"destTz\":\"" + tzOffsetStr + "\",";
    json += "\"wxAge\":\"" + wxAgeStr + "\",";
    json += "\"marine\":" + String(hasMarineData ? "true" : "false") + ",";
    json += "\"homewhere\":\"" + safeHome + "\",";
    json += "\"where\":\"" + safeWhere + "\",";
    json += "\"date\":\"" + String(dateBuf) + "\",";
    json += "\"time\":\"" + String(timeBuf) + "\",";
    json += "\"bg\":\"" + safeBg + "\",";
    json += "\"clkcol\":\"" + String(gClockHex) + "\",";
    json += "\"dim\":" + String(gDimmerEnabled ? "true" : "false") + ",";
    json += "\"wxen\":" + String(gWeatherEnabled ? "true" : "false") + ",";
    json += "\"isl1h\":" + String(gIslandPlusOne ? "true" : "false") + ",";
    json += "\"rainpct\":" + String(gRainAsPercent ? "true" : "false") + ",";
    json += "\"sound\":" + String(gSoundEnabled ? "true" : "false") + ",";
    json += "\"nvsEntries\":" + buildNvsJson();
    json += "}";

    otaServer.send(200, "application/json", json); });

  otaServer.on("/openiss", HTTP_POST, []()
               {
    triggerOpenIssFromWeb = true;
    otaServer.send(200, "text/plain", "Opening ISS Tracker!"); });

  otaServer.on("/openplanets", HTTP_POST, []()
               {
    triggerOpenPlanetsFromWeb = true;
    otaServer.send(200, "text/plain", "Opening Planets & Moon!"); });

  otaServer.on("/checkota", HTTP_GET, []()
               {
    String json = fetchRemoteVersionJson();
    if (json.length() > 0)
    {
      otaServer.send(200, "application/json", json);
    }
    else
    {
      otaServer.send(502, "text/plain", "GitHub unreachable");
    } });

  otaServer.on("/cloudota", HTTP_POST, []()
               {
    if (otaServer.hasArg("url"))
    {
      pendingCloudOtaUrl = otaServer.arg("url");
      otaServer.send(200, "text/plain", "Cloud OTA starting");
    }
    else
    {
      otaServer.send(400, "text/plain", "Missing url");
    } });

  otaServer.on("/resetnvs", HTTP_POST, []()
               {
    String ns = otaServer.arg("ns");
    ns.trim();
    if (ns != "holiday" && ns != "location" &&
        ns != "display" && ns != "touch" && ns != "geocode" && ns != "wifi_networks")
    {
      otaServer.send(400, "text/plain", "Invalid NVS category");
      return;
    }

    clearUserNvsNamespace(ns);
    otaServer.send(200, "text/plain", "Cleared " + ns + ". Rebooting...");
    delay(500);
    ESP.restart(); });

  otaServer.on("/resetall", HTTP_POST, []()
               {
    clearAllUserNvs();
    otaServer.send(200, "text/plain", "All user NVS cleared. Rebooting...");
    delay(500);
    ESP.restart(); });

  otaServer.on("/save", HTTP_POST, []()
               {
    String homeWhere = otaServer.arg("homewhere");
    homeWhere.trim();
    if (homeWhere.length() > 0)
    {
      strlcpy(gHomeWhere, homeWhere.c_str(), sizeof(gHomeWhere));
    }

    String where = otaServer.arg("where");
    String dateStr = otaServer.arg("date");
    String timeStr = otaServer.arg("time");

    if (dateStr.length() < 10 || timeStr.length() < 5)
    {
      otaServer.send(400, "text/plain", "Invalid date or time format.");
      return;
    }

    String year = dateStr.substring(0, 4);
    String month = dateStr.substring(5, 7);
    String day = dateStr.substring(8, 10);
    String hour = timeStr.substring(0, 2);
    String mins = timeStr.substring(3, 5);

    if (!isValidDateTime(hour.toInt(), mins.toInt(), day.toInt(), month.toInt(), year.toInt()))
    {
      otaServer.send(400, "text/plain", "Date or time out of valid range.");
      return;
    }

    gIslandPlusOne = otaServer.hasArg("isl1h");

    String bgChoice = otaServer.arg("bg");
    bgChoice.trim();
    if (bgChoice.length() == 0)
      bgChoice = "builtin";
    strlcpy(gBgSetting, bgChoice.c_str(), sizeof(gBgSetting));

    String clkCol = otaServer.arg("clkcol");
    clkCol.trim();
    if (clkCol.length() == 0)
      clkCol = "#06143a";
    setClockColorFromHex(clkCol);

    prefs.begin("location", false);
    prefs.putString("home_city", String(gHomeWhere));
    prefs.end();

    prefs.begin("display", false);
    prefs.putString("bg_file", String(gBgSetting));
    prefs.putString("clk_col", String(gClockHex));
    prefs.end();

    if (bgChoice == "builtin")
    {
      freeCustomBgBuffer();
      gHasValidFlashBg = false;
    }
    else if (bgChoice == "custom")
    {
      loadCustomBgFromFlash();
    }
    else
    {
      if (downloadPresetBgToFlash(bgChoice))
      {
        loadCustomBgFromFlash();
      }
    }

    writePreferences(hour, mins, day, month, year, where);
    otaServer.send(200, "text/plain", "OK"); });

  otaServer.on("/update", HTTP_POST, []()
               {
    bool ok = !Update.hasError() && otaInProgress;
    otaServer.sendHeader("Connection", "close");
    otaServer.send(200, "text/plain", ok ? "OK" : "FAIL");
    delay(1000);
    if (ok)
    {
      ESP.restart();
    } }, handleOTAUpload);

  otaServer.begin();
  Serial.printf("Setup at: http://%s.local (IP: %s)\n", otaHostname, WiFi.localIP().toString().c_str());
  return mdnsOk;
}


void drawOtaProgressScreen(const char *statusText, int percent)
{
  static String lastStatus = "";
  const int16_t barW = 264;
  const int16_t barH = 22;
  const int16_t barX = (SCREEN_W - barW) / 2;
  const int16_t barY = 96;

  if (!otaInProgress)
  {
    otaInProgress = true;
    lastStatus = "";
    drawModernHeader("Firmware Update");

    // Elevated dark-slate progress card (y = 40..186)
    tft.fillRoundRect(10, 40, SCREEN_W - 20, 146, 8, UI_CARD);
    tft.drawRoundRect(10, 40, SCREEN_W - 20, 146, 8, UI_ACCENT_DK);

    // Draw progress bar track ONCE so it never flickers on updates
    tft.fillRoundRect(barX, barY, barW, barH, 6, UI_CARD_ALT);
    tft.drawRoundRect(barX, barY, barW, barH, 6, UI_BORDER);

    // Bottom divider & safety notice matching other screens
    tft.drawFastHLine(10, 194, SCREEN_W - 20, UI_BORDER);
    tft.setFreeFont(nullptr);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(UI_TEXT_MUTED, UI_BG);
    tft.drawString("Do not power off device", SCREEN_W / 2, 214, 2);
  }

  tft.setFreeFont(nullptr);
  tft.setTextDatum(MC_DATUM);

  // Only redraw status text if the message changed
  String curStatus = String(statusText);
  if (curStatus != lastStatus)
  {
    lastStatus = curStatus;
    tft.setTextPadding(SCREEN_W - 40);
    tft.setTextColor(UI_ACCENT, UI_CARD);
    tft.drawString(curStatus, SCREEN_W / 2, 66, 2);
    tft.setTextPadding(0);
  }

  // Grow green progress fill smoothly without erasing the track
  int clampedPct = constrain(percent, 0, 100);
  int fillW = map(clampedPct, 0, 100, 0, barW - 4);
  if (fillW > 4)
  {
    tft.fillRoundRect(barX + 2, barY + 2, fillW, barH - 4, 4, UI_SUCCESS);
  }

  // Overwrite percentage readout in-place using text padding (zero black flash)
  String pctStr = String(clampedPct) + "%";
  tft.setTextPadding(120);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString(pctStr, SCREEN_W / 2, 148, 4);
  tft.setTextPadding(0);
  tft.setTextDatum(TL_DATUM);
}


// ============================================================================
// Touch, Audio & Display Helpers
// ============================================================================

bool getTouchPixel(uint16_t &x, uint16_t &y)
{
  if (gVirtualTapPending)
  {
    gVirtualTapPending = false;
    x = constrain(gVirtualTapX, (uint16_t)0, (uint16_t)(SCREEN_W - 1));
    y = constrain(gVirtualTapY, (uint16_t)0, (uint16_t)(SCREEN_H - 1));
    gLastTouchX = (int16_t)x;
    gLastTouchY = (int16_t)y;
    gLastTouchZ = 1000;
    return true;
  }

  if (!touch.touched())
    return false;
  TS_Point p = touch.getPoint();
  if (p.z <= TOUCH_MIN_Z)
    return false;

  long px = 0;
  long py = 0;

  if (gHasCornerCal)
  {
    float avgTopY = 0.5f * (float)(gCalTLY + gCalTRY);
    float avgBotY = 0.5f * (float)(gCalBLY + gCalBRY);
    float vFrac = 0.0f;
    if (fabsf(avgBotY - avgTopY) > 100.0f)
    {
      vFrac = constrain(((float)p.y - avgTopY) / (avgBotY - avgTopY), 0.0f, 1.0f);
    }

    float leftX  = (float)gCalTLX + vFrac * (float)(gCalBLX - gCalTLX);
    float rightX = (float)gCalTRX + vFrac * (float)(gCalBRX - gCalTRX);
    float uFrac = 0.0f;
    if (fabsf(rightX - leftX) > 100.0f)
    {
      uFrac = constrain(((float)p.x - leftX) / (rightX - leftX), 0.0f, 1.0f);
    }

    float topY = (float)gCalTLY + uFrac * (float)(gCalTRY - gCalTLY);
    float botY = (float)gCalBLY + uFrac * (float)(gCalBRY - gCalBLY);
    if (fabsf(botY - topY) > 100.0f)
    {
      vFrac = constrain(((float)p.y - topY) / (botY - topY), 0.0f, 1.0f);
    }

    px = (long)roundf(uFrac * (float)(SCREEN_W - 1));
    py = (long)roundf(vFrac * (float)(SCREEN_H - 1));
  }
  else
  {
    px = map((long)p.x, gTouchMinX, gTouchMaxX, SCREEN_W, 0);
    py = map((long)p.y, gTouchMinY, gTouchMaxY, SCREEN_H, 0);
  }

  x = (uint16_t)constrain(px, 0L, (long)(SCREEN_W - 1));
  y = (uint16_t)constrain(py, 0L, (long)(SCREEN_H - 1));

  gLastTouchX = (int16_t)x;
  gLastTouchY = (int16_t)y;
  gLastTouchZ = p.z;
  return true;
}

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

bool gMdnsOk = false;

void drawModernHeader(const char *title, const char *badgeText)
{
  tft.fillScreen(UI_BG);
  tft.fillRect(0, 0, SCREEN_W, 28, UI_CARD);
  tft.drawFastHLine(0, 28, SCREEN_W, UI_BORDER);

  // Left cyan accent bar
  tft.fillRoundRect(8, 6, 4, 16, 2, UI_ACCENT);

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString(title, 18, 14, 2);

  if (badgeText != nullptr && badgeText[0] != '\0')
  {
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(UI_ACCENT, UI_CARD);
    tft.drawString(badgeText, SCREEN_W - 10, 14, 2);
  }

  tft.setTextDatum(TL_DATUM);
}


void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                      const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE)
{
  tft.fillRoundRect(x, y, w, h, 7, fillCol);
  tft.drawRoundRect(x, y, w, h, 7, borderCol);
  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(textCol, fillCol);
  tft.drawString(label, x + (w / 2), y + (h / 2), 2);
  tft.setTextDatum(TL_DATUM);
}


void drawQrCodeCard(int16_t cardX, int16_t cardY, int16_t cardSize, const String &payload)
{
  QRCode qrcode;
  uint8_t version = 3; // Version 3 (29x29 modules) easily holds URLs & Wi-Fi strings up to 53 chars
  std::vector<uint8_t> qrcodeData(qrcode_getBufferSize(version));
  qrcode_initText(&qrcode, qrcodeData.data(), version, ECC_LOW, payload.c_str());

  // White card background acts as a clean quiet zone for reliable phone camera scanning
  tft.fillRoundRect(cardX, cardY, cardSize, cardSize, 8, TFT_WHITE);
  tft.drawRoundRect(cardX, cardY, cardSize, cardSize, 8, UI_ACCENT);

  int scale = (cardSize - 14) / qrcode.size;
  if (scale < 2)
    scale = 2;
  int qrPixelSize = qrcode.size * scale;
  int offsetX = cardX + ((cardSize - qrPixelSize) / 2);
  int offsetY = cardY + ((cardSize - qrPixelSize) / 2);

  for (uint8_t y = 0; y < qrcode.size; y++)
  {
    for (uint8_t x = 0; x < qrcode.size; x++)
    {
      if (qrcode_getModule(&qrcode, x, y))
      {
        tft.fillRect(offsetX + (x * scale), offsetY + (y * scale), scale, scale, TFT_BLACK);
      }
    }
  }
}




void drawMiniSparkCard(int16_t x, int16_t y, int16_t w, int16_t h,
                       const char *title, const String &valStr, uint16_t lineCol,
                       const uint8_t *hist, int count, int headIdx, int capacity)
{
  tft.fillRoundRect(x, y, w, h, 7, UI_CARD);
  tft.drawRoundRect(x, y, w, h, 7, UI_BORDER);

  tft.setFreeFont(nullptr);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString(title, x + 7, y + 5, 1);

  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(lineCol, UI_CARD);
  tft.drawString(valStr, x + w - 7, y + 5, 1);
  tft.setTextDatum(TL_DATUM);

  // Plot area inside card
  const int16_t gx = x + 6;
  const int16_t gy = y + 18;
  const int16_t gw = w - 12;
  const int16_t gh = h - 23;

  // Subtle midline guide
  tft.drawFastHLine(gx, gy + (gh / 2), gw, UI_CARD_ALT);

  if (count < 2)
    return;

  int startIdx = (headIdx - count + capacity) % capacity;
  for (int i = 1; i < count; i++)
  {
    int idx0 = (startIdx + i - 1) % capacity;
    int idx1 = (startIdx + i) % capacity;

    int x0 = gx + ((i - 1) * (gw - 1)) / (capacity - 1);
    int x1 = gx + (i * (gw - 1)) / (capacity - 1);
    int y0 = gy + gh - 1 - ((int)hist[idx0] * (gh - 2)) / 100;
    int y1 = gy + gh - 1 - ((int)hist[idx1] * (gh - 2)) / 100;

    tft.drawLine(x0, y0, x1, y1, lineCol);
    if (i == count - 1)
    {
      tft.fillCircle(x1, y1, 2, TFT_WHITE);
    }
  }
}
void showSystemMonitorScreen()
{
  drawModernHeader("System Monitor");

  const esp_partition_t *runPart = esp_ota_get_running_partition();
  String slotBadge = (runPart ? String(runPart->label) : String("app0")) + " | " + String(temperatureRead(), 0) + "C";
  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(UI_ACCENT, UI_CARD);
  tft.drawString(slotBadge, SCREEN_W - 10, 14, 2);
  tft.setTextDatum(TL_DATUM);

  // Shared Bottom Action Bar (y = 197..231)
  tft.drawFastHLine(10, 189, SCREEN_W - 20, UI_BORDER);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString("Live Telemetry", 12, 214, 2);
  tft.setTextDatum(TL_DATUM);

  const int16_t backX = 224;
  const int16_t backY = 197;
  const int16_t backW = 86;
  const int16_t backH = 34;
  drawModernButton(backX, backY, backW, backH, "Back", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);

  constexpr int CAP = 36;
  uint8_t hCpu0[CAP] = {};
  uint8_t hCpu1[CAP] = {};
  uint8_t hHeap[CAP] = {};
  uint8_t hRssi[CAP] = {};
  int count = 0;
  int head = 0;

  unsigned long lastTickMs = 0;
  uint32_t localLoops = 0;
  float localPeakMs = 0.0f;
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    unsigned long loopStartUs = micros();
    otaServer.handleClient();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= backY && ty <= (backY + backH))
      {
        tone(AZTOUCH_BEEPER, 880, 60);
        break;
      }
    }
    wasTouching = touching;

    unsigned long now = millis();
    if (lastTickMs == 0 || (now - lastTickMs >= 1000UL))
    {
      if (lastTickMs != 0)
      {
        updateCpuAndLoopStats(localLoops, localPeakMs);
      }
      lastTickMs = now;
      localLoops = 0;
      localPeakMs = 0.0f;

      uint32_t heapFree = ESP.getFreeHeap();
      uint32_t heapTot = max(1U, ESP.getHeapSize());
      int heapPct = constrain((int)((heapFree * 100UL) / heapTot), 0, 100);

      int rssi = WiFi.RSSI();
      int rssiPct = constrain(map(rssi, -95, -45, 0, 100), 0, 100);

      hCpu0[head] = (uint8_t)gCpuLoad0Pct;
      hCpu1[head] = (uint8_t)gCpuLoad1Pct;
      hHeap[head] = (uint8_t)heapPct;
      hRssi[head] = (uint8_t)rssiPct;
      head = (head + 1) % CAP;
      if (count < CAP)
        count++;

      drawMiniSparkCard(10, 35, 146, 70, "CORE 0 (WiFi)", String(gCpuLoad0Pct) + "%", UI_ACCENT, hCpu0, count, head, CAP);
      drawMiniSparkCard(164, 35, 146, 70, "CORE 1 (App)", String(gCpuLoad1Pct) + "%", TFT_GOLD, hCpu1, count, head, CAP);
      drawMiniSparkCard(10, 111, 146, 70, "FREE HEAP", String(heapFree / 1024) + " KB", UI_SUCCESS, hHeap, count, head, CAP);
      drawMiniSparkCard(164, 111, 146, 70, "WI-FI RSSI", String(rssi) + " dBm", TFT_MAGENTA, hRssi, count, head, CAP);
    }

    delay(15);
    localLoops++;
    float elapsedMs = (float)(micros() - loopStartUs) / 1000.0f;
    if (elapsedMs > localPeakMs)
      localPeakMs = elapsedMs;
  }
}


bool downloadPresetBgToFlash(const String &fileName)
{
  if (WiFi.status() != WL_CONNECTED || fileName.length() == 0)
    return false;

  String url = String("https://") + "raw." + "githubusercontent.com" +
               "/lowenna/holiday/master/backgrounds/" + fileName;
  Serial.printf("[BG] Downloading preset: %s\n", url.c_str());

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(8000);

  if (!http.begin(client, url))
    return false;

  int code = http.GET();
  if (code != HTTP_CODE_OK)
  {
    Serial.printf("[BG] Download HTTP %d\n", code);
    http.end();
    return false;
  }

  int len = http.getSize();
  if (len <= 512 || len > 65536)
  {
    Serial.printf("[BG] Invalid remote JPEG length: %d\n", len);
    http.end();
    return false;
  }

  if (!LittleFS.begin(true))
  {
    http.end();
    return false;
  }

  File f = LittleFS.open("/bg.jpg", "w");
  if (!f)
  {
    http.end();
    return false;
  }

  WiFiClient *stream = http.getStreamPtr();
  uint8_t chunk[512];
  size_t totalWritten = 0;
  unsigned long lastDataMs = millis();

  while (http.connected() && totalWritten < (size_t)len)
  {
    size_t avail = stream->available();
    if (avail > 0)
    {
      int n = stream->readBytes(chunk, min(avail, sizeof(chunk)));
      if (n > 0)
      {
        f.write(chunk, n);
        totalWritten += n;
        lastDataMs = millis();
      }
    }
    else
    {
      if (millis() - lastDataMs > 8000UL)
        break;
      delay(5);
    }
  }

  f.close();
  http.end();

  if (totalWritten != (size_t)len)
  {
    LittleFS.remove("/bg.jpg");
    Serial.println("[BG] Preset download incomplete");
    return false;
  }

  Serial.printf("[BG] Saved preset /bg.jpg (%u bytes)\n", (unsigned)totalWritten);
  return true;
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

void initHostname()
{
  uint64_t chipId = ESP.getEfuseMac();
  uint16_t shortId = (uint16_t)(chipId >> 32);
  snprintf(otaHostname, sizeof(otaHostname), "holiday-%04x", shortId);
}

bool isValidDateTime(int hour, int mins, int day, int month, int year)
{
  if (hour < 0 || hour > 23)
    return false;
  if (mins < 0 || mins > 59)
    return false;
  if (month < 1 || month > 12)
    return false;
  if (day < 1 || day > 31)
    return false;
  if (year < 2024 || year > 2100)
    return false;
  return true;
}

void readPreferences()
{
  // 1. Holiday Destination & Departure Date/Time
  prefs.begin("holiday", false);
  String hour = prefs.getString("hour", "");
  String mins = prefs.getString("minute", "");
  String day = prefs.getString("day", "");
  String month = prefs.getString("month", "");
  String year = prefs.getString("year", "");
  String where = prefs.getString("destination", "");
  gIslandPlusOne = prefs.getBool("island_plus_one", false);

  hour.trim();
  mins.trim();
  day.trim();
  month.trim();
  year.trim();
  where.trim();

  if (hour.length() == 0 || day.length() == 0 || month.length() == 0 || year.length() == 0)
  {
    hour = "10";
    mins = "00";
    day = "05";
    month = "12";
    year = "2026";
    if (where.length() == 0)
      where = "Horubadhoo";

    prefs.putString("destination", where);
    prefs.putString("year", year);
    prefs.putString("month", month);
    prefs.putString("day", day);
    prefs.putString("hour", hour);
    prefs.putString("minute", mins);
    prefs.putBool("island_plus_one", gIslandPlusOne);
  }
  prefs.end();

  // 2. Home Location
  prefs.begin("location", false);
  String homeWhere = prefs.getString("home_city", "");
  homeWhere.trim();
  if (homeWhere.length() == 0)
  {
    homeWhere = "Croydon";
    prefs.putString("home_city", homeWhere);
  }
  prefs.end();

  // 3. Display, Weather, Audio & App Mode
  prefs.begin("display", false);
  if (!prefs.isKey("auto_dim"))
    prefs.putBool("auto_dim", true);
  if (!prefs.isKey("weather_enabled"))
    prefs.putBool("weather_enabled", true);
  if (!prefs.isKey("rain_as_percent"))
    prefs.putBool("rain_as_percent", false);
  if (!prefs.isKey("sound_enabled"))
    prefs.putBool("sound_enabled", true);
  if (!prefs.isKey("formula1_mode"))
    prefs.putBool("formula1_mode", false);
  if (!prefs.isKey("bg_file"))
    prefs.putString("bg_file", "builtin");
  if (!prefs.isKey("clk_col"))
    prefs.putString("clk_col", "#06143a");

  gDimmerEnabled = prefs.getBool("auto_dim", true);
  gWeatherEnabled = prefs.getBool("weather_enabled", true);
  gRainAsPercent = prefs.getBool("rain_as_percent", false);
  gSoundEnabled = prefs.getBool("sound_enabled", true);
  gF1ModeEnabled = prefs.getBool("formula1_mode", false);

  String bgFile = prefs.getString("bg_file", "builtin");
  bgFile.trim();
  if (bgFile.length() == 0)
    bgFile = "builtin";
  strlcpy(gBgSetting, bgFile.c_str(), sizeof(gBgSetting));

  String clkCol = prefs.getString("clk_col", "#06143a");
  setClockColorFromHex(clkCol);
  prefs.end();

  loadCustomBgFromFlash();

  // 4. Touchscreen Calibration (supports both 4-corner bilinear and legacy linear bounds)
  prefs.begin("touch", true);
  bool hasSavedCal = prefs.isKey("min_x");
  gTouchMinX = (int16_t)prefs.getInt("min_x", DEFAULT_TOUCH_MIN_X);
  gTouchMaxX = (int16_t)prefs.getInt("max_x", DEFAULT_TOUCH_MAX_X);
  gTouchMinY = (int16_t)prefs.getInt("min_y", DEFAULT_TOUCH_MIN_Y);
  gTouchMaxY = (int16_t)prefs.getInt("max_y", DEFAULT_TOUCH_MAX_Y);

  gHasCornerCal = prefs.isKey("tl_x") && prefs.isKey("br_x");
  if (gHasCornerCal)
  {
    gCalTLX = (int16_t)prefs.getInt("tl_x", gTouchMaxX);
    gCalTLY = (int16_t)prefs.getInt("tl_y", gTouchMinY);
    gCalTRX = (int16_t)prefs.getInt("tr_x", gTouchMinX);
    gCalTRY = (int16_t)prefs.getInt("tr_y", gTouchMinY);
    gCalBRX = (int16_t)prefs.getInt("br_x", gTouchMinX);
    gCalBRY = (int16_t)prefs.getInt("br_y", gTouchMaxY);
    gCalBLX = (int16_t)prefs.getInt("bl_x", gTouchMaxX);
    gCalBLY = (int16_t)prefs.getInt("bl_y", gTouchMaxY);
  }
  prefs.end();

  Serial.printf("[TOUCH] Boot cal (%s): X:[%d..%d] Y:[%d..%d]\n",
                gHasCornerCal ? "4-CORNER" : (hasSavedCal ? "LINEAR" : "DEFAULT"),
                gTouchMinX, gTouchMaxX, gTouchMinY, gTouchMaxY);

  int h = hour.toInt();
  int m = mins.toInt();
  int d = day.toInt();
  int mo = month.toInt();
  int y = year.toInt();

  if (!isValidDateTime(h, m, d, mo, y))
  {
    h = 10; m = 0; d = 5; mo = 12; y = 2026;
  }

  snprintf(gHour, sizeof(gHour), "%02d", h);
  snprintf(gMins, sizeof(gMins), "%02d", m);
  snprintf(gDay, sizeof(gDay), "%02d", d);
  snprintf(gMonth, sizeof(gMonth), "%02d", mo);
  snprintf(gYear, sizeof(gYear), "%04d", y);

  if (where.length() == 0)
    where = "Holiday";
  strlcpy(gWhere, where.c_str(), sizeof(gWhere));
  strlcpy(gHomeWhere, homeWhere.c_str(), sizeof(gHomeWhere));
}


constexpr int MAX_WIFI_SLOTS = 5;

void saveWifiSlot(const String &ssid, const String &pass)
{
  if (ssid.length() == 0)
    return;

  String ssids[MAX_WIFI_SLOTS];
  String passes[MAX_WIFI_SLOTS];
  int count = 0;

  prefs.begin("wifi_networks", false);
  for (int i = 0; i < MAX_WIFI_SLOTS; i++)
  {
    String s = prefs.getString(("ssid_" + String(i)).c_str(), "");
    String p = prefs.getString(("password_" + String(i)).c_str(), "");
    if (s.length() > 0 && s != ssid && count < (MAX_WIFI_SLOTS - 1))
    {
      ssids[count] = s;
      passes[count] = p;
      count++;
    }
  }

  prefs.putString("ssid_0", ssid);
  prefs.putString("password_0", pass);
  for (int i = 0; i < count; i++)
  {
    prefs.putString(("ssid_" + String(i + 1)).c_str(), ssids[i]);
    prefs.putString(("password_" + String(i + 1)).c_str(), passes[i]);
  }
  for (int i = count + 1; i < MAX_WIFI_SLOTS; i++)
  {
    prefs.remove(("ssid_" + String(i)).c_str());
    prefs.remove(("password_" + String(i)).c_str());
  }
  prefs.end();
}

int loadSavedWifiSlots(WiFiMulti &wmMulti, String &summaryLabel)
{
  int count = 0;
  String firstSsid = "";

  prefs.begin("wifi_networks", true);
  for (int i = 0; i < MAX_WIFI_SLOTS; i++)
  {
    String s = prefs.getString(("ssid_" + String(i)).c_str(), "");
    String p = prefs.getString(("password_" + String(i)).c_str(), "");
    if (s.length() > 0)
    {
      wmMulti.addAP(s.c_str(), (p.length() > 0) ? p.c_str() : nullptr);
      if (count == 0)
        firstSsid = s;
      count++;
    }
  }
  prefs.end();

  if (count == 0)
    summaryLabel = "";
  else if (count == 1)
    summaryLabel = firstSsid;
  else
    summaryLabel = String(count) + " saved networks";

  return count;
}

void writePreferences(String hour, String mins, String day,
                      String month, String year, String where)
{
  hour.trim();
  mins.trim();
  day.trim();
  month.trim();
  year.trim();
  where.trim();

  int h = hour.toInt();
  int m = mins.toInt();
  int d = day.toInt();
  int mo = month.toInt();
  int y = year.toInt();

  if (!isValidDateTime(h, m, d, mo, y))
  {
    Serial.printf("[CFG] Invalid date/time: %s:%s %s/%s/%s\n",
                  hour.c_str(), mins.c_str(), day.c_str(), month.c_str(), year.c_str());
    return;
  }

  String destClean = (where.length() > 0) ? where : String("Holiday");
  bool destChanged = !destClean.equalsIgnoreCase(String(gWhere));

  if (!prefs.begin("holiday", false))
  {
    Serial.println("[CFG] Failed to open NVS namespace 'holiday'");
    return;
  }

  bool prevPlusOne = prefs.getBool("island_plus_one", false);
  bool tzChanged = (prevPlusOne != gIslandPlusOne);

  prefs.putString("destination", destClean);
  prefs.putString("year", year);
  prefs.putString("month", month);
  prefs.putString("day", day);
  prefs.putString("hour", hour);
  prefs.putString("minute", mins);
  prefs.putBool("island_plus_one", gIslandPlusOne);
  prefs.end();

  // Update active RAM configuration immediately
  snprintf(gHour, sizeof(gHour), "%02d", h);
  snprintf(gMins, sizeof(gMins), "%02d", m);
  snprintf(gDay, sizeof(gDay), "%02d", d);
  snprintf(gMonth, sizeof(gMonth), "%02d", mo);
  snprintf(gYear, sizeof(gYear), "%04d", y);
  strlcpy(gWhere, destClean.c_str(), sizeof(gWhere));

  // Recompute target Unix timestamp (rawhol)
  struct tm holtimeinfo = {};
  holtimeinfo.tm_hour = h;
  holtimeinfo.tm_min = m;
  holtimeinfo.tm_mday = d;
  holtimeinfo.tm_mon = mo - 1;
  holtimeinfo.tm_year = y - 1900;
  holtimeinfo.tm_isdst = -1;
  time_t newRawHol = mktime(&holtimeinfo);
  if (newRawHol != (time_t)-1)
  {
    rawhol = newRawHol;
  }
  holidayCelebrated = false;

  // Only clear cached coordinates & weather when destination or +1h offset changed
  if (destChanged || tzChanged)
  {
    if (prefs.begin("geocode", false))
    {
      prefs.clear();
      prefs.end();
    }

    hasCachedCoords = false;
    hasHomeCoords = false;
    weatherGeoFailed = false;
    homeGeoFailed = false;
    hasDestUtcOffset = false;
    weatherTempStr = "";
    weatherCondStr = "";
    lastWeatherFetchMs = millis();
    startBackgroundWeatherFetch();
  }

  // Queue immediate screen redraw on Core 1 loop()
  gSettingsUpdatedRedraw = true;
}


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


unsigned long lastBacklightBoostMs = 0;

void initBacklightPWM()
{
  ledcSetup(BL_PWM_CHANNEL, 5000, 8); // 5 kHz eliminates LCD scan-rate beat flicker
  ledcAttachPin(15, BL_PWM_CHANNEL);  // AZ-Touch MOD backlight is GPIO 15
  ledcWrite(BL_PWM_CHANNEL, BL_BRIGHT_DAY);
  currentBacklightLevel = BL_BRIGHT_DAY;
}

void wakeFromDimClockMode(bool isArrived)
{
  if (!inDimClockMode)
    return;

  inDimClockMode = false;

  if (gF1ModeEnabled)
  {
    if (hasF1ScheduleLoaded())
      drawF1MainStatic();
    else
      drawF1SplashScreen();
    return;
  }

  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  if (gWeatherEnabled)
  {
    drawWeatherBadge();
  }
}

void updateAutoBacklight(bool isArrived)
{
  extern bool isClockModePillVisible;
  const unsigned long BL_CLOCK_ONLY_DELAY_MS = 300000UL + 45000UL;

  if (!gDimmerEnabled)
  {
    if (inDimClockMode)
    {
      wakeFromDimClockMode(isArrived);
    }
    if (currentBacklightLevel != BL_BRIGHT_DAY)
    {
      currentBacklightLevel = BL_BRIGHT_DAY;
      ledcWrite(BL_PWM_CHANNEL, currentBacklightLevel);
    }
    return;
  }

  unsigned long now = millis();
  unsigned long sinceTouch = now - lastBacklightBoostMs;

  if (sinceTouch < BL_BOOST_MS)
  {
    if (inDimClockMode)
    {
      wakeFromDimClockMode(isArrived);
    }
    if (currentBacklightLevel != BL_BRIGHT_DAY)
    {
      currentBacklightLevel = BL_BRIGHT_DAY;
      ledcWrite(BL_PWM_CHANNEL, currentBacklightLevel);
    }
  }
  else if (sinceTouch < (BL_BOOST_MS + BL_FADE_MS))
  {
    if (inDimClockMode)
    {
      wakeFromDimClockMode(isArrived);
    }
    uint32_t elapsed = sinceTouch - BL_BOOST_MS;
    uint8_t targetLevel = BL_BRIGHT_DAY +
                          (uint8_t)(((uint32_t)(BL_BRIGHT_NIGHT - BL_BRIGHT_DAY) * elapsed) / BL_FADE_MS);
    if (abs((int)targetLevel - (int)currentBacklightLevel) >= 2)
    {
      currentBacklightLevel = targetLevel;
      ledcWrite(BL_PWM_CHANNEL, currentBacklightLevel);
    }
  }
  else
  {
    if (currentBacklightLevel != BL_BRIGHT_NIGHT)
    {
      currentBacklightLevel = BL_BRIGHT_NIGHT;
      ledcWrite(BL_PWM_CHANNEL, currentBacklightLevel);
    }

    if (!inDimClockMode && !isWeatherPopupOpen &&
        sinceTouch >= (BL_BOOST_MS + BL_FADE_MS + BL_CLOCK_ONLY_DELAY_MS))
    {
      inDimClockMode = true;
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      tft.fillScreen(TFT_BLACK);
    }
  }
}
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


void runTouchCalibration()
{
  const int16_t margin = 24;
  const int16_t targets[4][2] = {
      {margin, margin},                               // 0: Top-Left
      {SCREEN_W - 1 - margin, margin},                // 1: Top-Right
      {SCREEN_W - 1 - margin, SCREEN_H - 1 - margin}, // 2: Bottom-Right
      {margin, SCREEN_H - 1 - margin}                 // 3: Bottom-Left
  };
  const char *stepNames[4] = {"TL", "TR", "BR", "BL"};

  long rawX[4] = {};
  long rawY[4] = {};

  unsigned long liftWait = millis();
  while (touch.touched() && (millis() - liftWait < 2000UL))
  {
    otaServer.handleClient();
    delay(20);
  }

  for (int step = 0; step < 4; step++)
  {
    drawModernHeader("Touch Calibration");

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(UI_ACCENT, UI_CARD);
    tft.drawString(String(step + 1) + " / 4", SCREEN_W - 10, 14, 2);

    tft.fillRoundRect(46, 86, SCREEN_W - 92, 68, 8, UI_CARD);
    tft.drawRoundRect(46, 86, SCREEN_W - 92, 68, 8, UI_BORDER);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("Tap center of crosshair", SCREEN_W / 2, 108, 2);
    tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
    tft.drawString("Use fingernail or stylus", SCREEN_W / 2, 130, 2);
    tft.setTextDatum(TL_DATUM);

    int16_t cx = targets[step][0];
    int16_t cy = targets[step][1];

    auto drawCrosshair = [&](uint16_t ringCol, uint16_t coreCol) {
      tft.drawCircle(cx, cy, 13, ringCol);
      tft.drawCircle(cx, cy, 7, ringCol);
      tft.drawFastHLine(cx - 17, cy, 35, ringCol);
      tft.drawFastVLine(cx, cy - 17, 35, ringCol);
      tft.fillCircle(cx, cy, 3, coreCol);
    };

    drawCrosshair(UI_ACCENT, TFT_WHITE);

    bool captured = false;
    while (!captured)
    {
      otaServer.handleClient();
      if (touch.touched())
      {
        TS_Point p = touch.getPoint();
        if (p.z > TOUCH_MIN_Z)
        {
          long sumX = 0, sumY = 0, sumZ = 0;
          int samples = 0;
          for (int s = 0; s < 10; s++)
          {
            if (touch.touched())
            {
              TS_Point sp = touch.getPoint();
              if (sp.z > TOUCH_MIN_Z)
              {
                sumX += sp.x;
                sumY += sp.y;
                sumZ += sp.z;
                samples++;
              }
            }
            delay(12);
          }

          if (samples >= 4)
          {
            rawX[step] = sumX / samples;
            rawY[step] = sumY / samples;
            Serial.printf("[CAL] Step %d (%s) target=(%d,%d) raw=(%ld,%ld, z_avg=%ld, samples=%d)\n",
                          step + 1, stepNames[step], cx, cy,
                          rawX[step], rawY[step], sumZ / samples, samples);
            captured = true;
            drawCrosshair(UI_SUCCESS, UI_SUCCESS);
            playBeep(1047, 55);
          }
        }
      }
      delay(15);
    }

    while (touch.touched())
    {
      otaServer.handleClient();
      delay(20);
    }
    delay(180);
  }

  long rawAtLeft  = (rawX[0] + rawX[3]) / 2;
  long rawAtRight = (rawX[1] + rawX[2]) / 2;
  long rawAtTop   = (rawY[0] + rawY[1]) / 2;
  long rawAtBot   = (rawY[2] + rawY[3]) / 2;

  float spanX = (float)(SCREEN_W - 1 - 2 * margin);
  float spanY = (float)(SCREEN_H - 1 - 2 * margin);
  float slopeX = (float)(rawAtLeft - rawAtRight) / spanX;
  float slopeY = (float)(rawAtBot - rawAtTop) / spanY;

  int16_t newMaxX = (int16_t)roundf((float)rawAtLeft + slopeX * (float)margin);
  int16_t newMinX = (int16_t)roundf((float)rawAtRight - slopeX * (float)margin);
  int16_t newMaxY = (int16_t)roundf((float)rawAtTop - slopeY * (float)margin);
  int16_t newMinY = (int16_t)roundf((float)rawAtBot + slopeY * (float)margin);

  // Extrapolate all 4 true screen corners to compensate for trapezoidal panel skew
  float topSlopeX = (float)(rawX[0] - rawX[1]) / spanX;
  float botSlopeX = (float)(rawX[3] - rawX[2]) / spanX;
  float leftSlopeY  = (float)(rawY[3] - rawY[0]) / spanY;
  float rightSlopeY = (float)(rawY[2] - rawY[1]) / spanY;

  int16_t tlX = (int16_t)roundf((float)rawX[0] + topSlopeX * (float)margin);
  int16_t trX = (int16_t)roundf((float)rawX[1] - topSlopeX * (float)margin);
  int16_t brX = (int16_t)roundf((float)rawX[2] - botSlopeX * (float)margin);
  int16_t blX = (int16_t)roundf((float)rawX[3] + botSlopeX * (float)margin);

  int16_t tlY = (int16_t)roundf((float)rawY[0] - leftSlopeY * (float)margin);
  int16_t trY = (int16_t)roundf((float)rawY[1] - rightSlopeY * (float)margin);
  int16_t brY = (int16_t)roundf((float)rawY[2] + rightSlopeY * (float)margin);
  int16_t blY = (int16_t)roundf((float)rawY[3] + leftSlopeY * (float)margin);

  if (abs(newMaxX - newMinX) > 800 && abs(newMaxY - newMinY) > 800)
  {
    gTouchMinX = newMinX;
    gTouchMaxX = newMaxX;
    gTouchMinY = newMinY;
    gTouchMaxY = newMaxY;

    gCalTLX = tlX; gCalTLY = tlY;
    gCalTRX = trX; gCalTRY = trY;
    gCalBRX = brX; gCalBRY = brY;
    gCalBLX = blX; gCalBLY = blY;
    gHasCornerCal = true;

    prefs.begin("touch", false);
    prefs.putInt("min_x", gTouchMinX);
    prefs.putInt("max_x", gTouchMaxX);
    prefs.putInt("min_y", gTouchMinY);
    prefs.putInt("max_y", gTouchMaxY);
    prefs.putInt("tl_x", gCalTLX);
    prefs.putInt("tl_y", gCalTLY);
    prefs.putInt("tr_x", gCalTRX);
    prefs.putInt("tr_y", gCalTRY);
    prefs.putInt("br_x", gCalBRX);
    prefs.putInt("br_y", gCalBRY);
    prefs.putInt("bl_x", gCalBLX);
    prefs.putInt("bl_y", gCalBLY);
    prefs.end();

    Serial.printf("[CAL] Saved 4-corner TL:(%d,%d) TR:(%d,%d) BR:(%d,%d) BL:(%d,%d)\n",
                  gCalTLX, gCalTLY, gCalTRX, gCalTRY, gCalBRX, gCalBRY, gCalBLX, gCalBLY);

    drawModernHeader("Touch Calibration");
    tft.fillRoundRect(20, 66, SCREEN_W - 40, 106, 8, UI_CARD);
    tft.drawRoundRect(20, 66, SCREEN_W - 40, 106, 8, UI_SUCCESS_DK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(UI_SUCCESS, UI_CARD);
    tft.drawString("Calibration Saved!", SCREEN_W / 2, 98, 4);
    tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
    tft.drawString("4-Corner Calibrated", SCREEN_W / 2, 138, 2);
    tft.setTextDatum(TL_DATUM);
    playBeep(1319, 90);
    delay(1400);
  }
  else
  {
    showScreenError("CALIBRATION FAILED", "Touches too close together.\nKeeping previous settings.", true, 2000);
  }
}

void purgeLegacyNvsNamespaces()
{
  auto isProtectedNamespace = [](const String &ns) -> bool {
    return (ns == "holiday" || ns == "location" ||
            ns == "display" || ns == "touch" || ns == "geocode" ||
            ns == "wifi_networks" ||
            ns == "nvs.net80211" || ns == "phy" || ns == "dhcp_state");
  };

  std::vector<String> legacyList;
  nvs_iterator_t it = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY);
  while (it != nullptr)
  {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);
    String ns = String(info.namespace_name);
    if (!isProtectedNamespace(ns))
    {
      bool alreadyQueued = false;
      for (const String &existing : legacyList)
      {
        if (existing == ns)
        {
          alreadyQueued = true;
          break;
        }
      }
      if (!alreadyQueued)
        legacyList.push_back(ns);
    }
    it = nvs_entry_next(it);
  }

  for (const String &ns : legacyList)
  {
    if (prefs.begin(ns.c_str(), false))
    {
      prefs.clear();
      prefs.end();
      Serial.printf("[NVS] Purged legacy namespace: %s\n", ns.c_str());
    }
  }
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
  pinMode(AZTOUCH_TOUCH_CS, OUTPUT);
  digitalWrite(AZTOUCH_TOUCH_CS, HIGH);
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI);
  touch.begin();
  touch.setRotation(1);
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
