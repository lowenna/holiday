#include <WiFiManager.h>
#include <WiFiMulti.h>
#include <esp_wifi.h>
#include <Preferences.h>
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
#include "fw_version.h"
#include "ota_updater.h"
#include <qrcode.h>
#include <vector>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>
#include "otawebpage.h"
#include "f1.h"



/*
 AI Prompt
 You've been helping me with this project. I'm not including all files, but the main
 ones for now can be at

 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/google-ai-main.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/iss.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/weather.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/audio.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/eyes.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/src/ota_updater.cpp
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/maldives.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/platformio.ini
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/ota_updater.h


 This is the second batch of files
  https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/otawebpage.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/iss.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/audio.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/FreeSans7pt7b.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/fw_version.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/include/NotoSansBold36.h
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/publish.cmd
 https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/scripts/publish_firmware.py

 
 Can you confirm you can see ALL these files. I know the URLs are correct, but sometimes
 you only read some of them. Make sure every link above is read.
 
 Once read, please confirm what they do so I can be sure
 you can help me update it. 
 
 The target device is an ESP32 AZ-Delivery DevKit V4 with a 2.8" AZ-Touch MOD display. 
 
 The project is a holiday countdown timer with OTA firmware update, weather info, 
 and birthday celebration features.
 */

char otaHostname[24];
WebServer otaServer(80);
bool otaInProgress = false;

extern void updateScreenSaverEyes(bool);                          // eyes.cpp
extern bool handleScreenSaverTap();                               // eyes.cpp
extern void releaseCrabSprite();                                  // eyes.cpp
extern void drawScreenSaverClock(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawlocal, int driftOffset); // eyes.cpp
extern int getScreenSaverDriftOffset();                           // eyes.cpp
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
// 0 = Time Left (DD.HH:MM:SS), 1 = Destination Local Time (HH:MM:SS), 2 = UK Local Time (HH:MM:SS)
int countdownClockMode = 0;
void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH);
void drawWifiSignalBars(int x, int y);

// ============================================================================
// Hardware & Layout Constants
// ============================================================================
constexpr uint8_t AZTOUCH_BEEPER = 21;
constexpr uint8_t AZTOUCH_TOUCH_CS = 14;
constexpr uint8_t AZTOUCH_TOUCH_IRQ = 27;

// AZ-Touch MOD V01-03, 2.8" display fixed calibration values
constexpr int16_t TOUCH_MIN_X = 370;
constexpr int16_t TOUCH_MIN_Y = 470;
constexpr int16_t TOUCH_MAX_X = 3700;
constexpr int16_t TOUCH_MAX_Y = 3600;
constexpr int16_t TOUCH_MIN_Z = 250;

// Screen layout coordinates (320x240 landscape)
constexpr int16_t SCREEN_W = 320;
constexpr int16_t SCREEN_H = 240;
constexpr int16_t TOP_BAR_H = 24; // Top bar overlay area (y = 0..23)
constexpr int16_t TOP_LINE_Y = 24;
constexpr int16_t BG_IMAGE_Y = 0;          // Draw background starting at top edge (y = 0)
constexpr int16_t BG_IMAGE_MAX_H = 240;  // Allow full 240px screen height
constexpr int16_t COUNTDOWN_Y = 169;
constexpr int16_t COUNTDOWN_H = 48;
constexpr int16_t BOT_LINE_Y = 216;
constexpr int16_t BOT_TEXT_Y = 216; // Bottom bar overlay area (y = 216..239)

extern int16_t WHERE_Y;
extern unsigned long WEATHER_INTERVAL_MS;
extern unsigned long lastWeatherFetchMs;

// ============================================================================
// Blinking Eyes Screen Saver (Activates after SCREENSAVER_TIMEROUT_MS of no touch)
// ============================================================================
constexpr unsigned long SCREENSAVER_TIMEOUT_MS = 300000UL * 12; // 5 mins is 300000UL
//const unsigned long SCREENSAVER_TIMEOUT_MS = 15000UL; // 15 seconds for testing (revert to 3600000UL after)

bool inScreenSaver = false;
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

bool gScreensaverEnabled = true;
bool gWeatherEnabled = true;
bool gDimmerEnabled = true;
bool gIslandPlusOne = false;
bool gBirthdayEnabled = false;
bool gRainAsPercent = false;
int gBdayMonth = 1;
int gBdayDay = 1;
int gLastCelebratedBdayYear = -1;
bool isBirthdayPopupOpen = false;
unsigned long birthdayPopupOpenedMs = 0;
bool triggerTestBirthday = false;
bool triggerTestScreensaver = false;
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

    bool isSecret = (ns == "wifi5" && key.startsWith("p")) ||
                    (ns == "nvs.net80211" && key.indexOf("pswd") >= 0);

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
          valStr = (ns == "hol") ? (v ? "true" : "false") : String(v);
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
          valStr = "blob (" + String(bLen) + "B)";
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

    prefs.begin("hol", true);
    size_t nvsFree = prefs.freeEntries();
    prefs.end();
    float chipTempC = temperatureRead();
    if (isnan(chipTempC) || isinf(chipTempC))
      chipTempC = 0.0f;

    int brightnessPct = (int)roundf(((255.0f - (float)currentBacklightLevel) / 255.0f) * 100.0f);
    String screenMode = "Active (" + String(brightnessPct) + "%)";
    if (inScreenSaver)
      screenMode = "Crab Screensaver";
    else if (inDimClockMode)
      screenMode = "Dim Clock Only";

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

    char dateBuf[16], timeBuf[16], bdayBuf[16];
    snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", atoi(gYear), atoi(gMonth), atoi(gDay));
    snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", atoi(gHour), atoi(gMins));
    snprintf(bdayBuf, sizeof(bdayBuf), "%04d-%02d-%02d", atoi(gYear), gBdayMonth, gBdayDay);

    String safeHome = String(gHomeWhere);
    safeHome.replace("\\", "\\\\");
    safeHome.replace("\"", "\\\"");

    String safeWhere = String(gWhere);
    safeWhere.replace("\\", "\\\\");
    safeWhere.replace("\"", "\\\"");

    String json;
    json.reserve(1500);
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
    json += "\"bday\":\"" + String(bdayBuf) + "\",";
    json += "\"ssaver\":" + String(gScreensaverEnabled ? "true" : "false") + ",";
    json += "\"dim\":" + String(gDimmerEnabled ? "true" : "false") + ",";
    json += "\"wxen\":" + String(gWeatherEnabled ? "true" : "false") + ",";
    json += "\"isl1h\":" + String(gIslandPlusOne ? "true" : "false") + ",";
    json += "\"bdayen\":" + String(gBirthdayEnabled ? "true" : "false") + ",";
    json += "\"rainpct\":" + String(gRainAsPercent ? "true" : "false") + ",";
    json += "\"sound\":" + String(gSoundEnabled ? "true" : "false") + ",";
    json += "\"nvsEntries\":" + buildNvsJson();
    json += "}";

    otaServer.send(200, "application/json", json); });


  otaServer.on("/testbday", HTTP_POST, []()
               {
    triggerTestBirthday = true;
    otaServer.send(200, "text/plain", "Birthday celebration triggered!"); });

  otaServer.on("/testssaver", HTTP_POST, []()
               {
    triggerTestScreensaver = true;
    otaServer.send(200, "text/plain", "Screensaver triggered!"); });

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

  otaServer.on("/clearhol", HTTP_POST, []()
               {
    prefs.begin("hol", false);
    prefs.clear();
    prefs.end();

    otaServer.send(200, "text/plain", "Holiday NVS cleared. Rebooting...");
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
    String bdayStr = otaServer.arg("bday");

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

    gScreensaverEnabled = otaServer.hasArg("screensaver");
    gDimmerEnabled = otaServer.hasArg("dim");
    gIslandPlusOne = otaServer.hasArg("isl1h");
    gBirthdayEnabled = otaServer.hasArg("birthday.celebrate");

    if (bdayStr.length() >= 10)
    {
      int bm = bdayStr.substring(5, 7).toInt();
      int bd = bdayStr.substring(8, 10).toInt();
      if (bm >= 1 && bm <= 12 && bd >= 1 && bd <= 31)
      {
        gBdayMonth = bm;
        gBdayDay = bd;
      }
    }

    prefs.begin("hol", false);
    prefs.putString("homewhere", String(gHomeWhere));
    prefs.putBool("screensaver", gScreensaverEnabled);
    prefs.putBool("dim", gDimmerEnabled);
    prefs.putBool("isl1h", gIslandPlusOne);
    prefs.putBool("birthday.celebrate", gBirthdayEnabled);
    prefs.putInt("birthday.month", gBdayMonth);
    prefs.putInt("birthday.day", gBdayDay);

    prefs.end();

    String resp = "<html><head><meta name='viewport' content='width=device-width,initial-scale=1'></head>"
                  "<body style='font-family:-apple-system,sans-serif;background:#111;color:#4dd0e1;text-align:center;padding:48px 20px'>"
                  "<h2>Settings Saved!</h2>"
                  "<p style='color:#eee'>Rebooting device now...</p>"
                  "<p id='cd' style='color:#aaa;font-size:14px'>Reloading page in 8 seconds...</p>"
                  "<script>let s=8;setInterval(()=>{s--;if(s>0){document.getElementById('cd').textContent='Reloading page in '+s+' seconds...';}else{window.location.href='/';}},1000);</script>"
                  "</body></html>";
    otaServer.send(200, "text/html", resp);
    delay(400);

    writePreferences(hour, mins, day, month, year, where); });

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
  if (!touch.touched())
    return false;
  TS_Point p = touch.getPoint();
  if (p.z <= TOUCH_MIN_Z)
    return false;

  long px = map((long)p.x, TOUCH_MIN_X, TOUCH_MAX_X, SCREEN_W, 0);
  long py = map((long)p.y, TOUCH_MIN_Y, TOUCH_MAX_Y, SCREEN_H, 0);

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

bool tftOutputMainBg(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= BG_IMAGE_MAX_H)
    return false;
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}

// Formats a time_t as "Sat 5th Dec 10AM" or "Sat 5th Dec 10:05AM"
// Formats a time_t as "Sat 5th Dec 10AM" (or "Sat 5th Dec 10:05:32AM" when includeSeconds = true)
// Formats a time_t as "Sat 5th Dec 10AM" (when includeSeconds = false)
// or 24-hour "Sat 5th Dec 20:05:32" (when includeSeconds = true)
String formatPrettyDateTime(time_t t, bool includeSeconds = false)
{
  struct tm tmVal;
  localtime_r(&t, &tmVal);

  const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

  int day = tmVal.tm_mday;
  const char *suffix = "th";
  if (day % 100 < 11 || day % 100 > 13)
  {
    if (day % 10 == 1)
      suffix = "st";
    else if (day % 10 == 2)
      suffix = "nd";
    else if (day % 10 == 3)
      suffix = "rd";
  }

  String res = String(days[tmVal.tm_wday]) + " " + String(day) + suffix + " " +
               String(months[tmVal.tm_mon]) + " ";

  if (includeSeconds)
  {
    // 24-hour format with leading zeros and no AM/PM (e.g., "20:05:32")
    res += (tmVal.tm_hour < 10 ? "0" : "") + String(tmVal.tm_hour);
    res += (tmVal.tm_min < 10 ? ":0" : ":") + String(tmVal.tm_min);
    res += (tmVal.tm_sec < 10 ? ":0" : ":") + String(tmVal.tm_sec);
  }
  else
  {
    // 12-hour compact format for bottom-right target date (e.g., "10AM" or "10:05AM")
    int hour12 = tmVal.tm_hour % 12;
    if (hour12 == 0)
      hour12 = 12;
    const char *ampm = (tmVal.tm_hour >= 12) ? "PM" : "AM";

    res += String(hour12);
    if (tmVal.tm_min > 0)
    {
      res += (tmVal.tm_min < 10 ? ":0" : ":") + String(tmVal.tm_min);
    }
    res += ampm;
  }

  return res;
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

struct tm getActiveLocalTm(time_t rawLocal)
{
  struct tm resTm;
  if (hasDestUtcOffset)
  {
    time_t destEpoch = rawLocal + getEffectiveDestOffsetSec();
    gmtime_r(&destEpoch, &resTm);
  }
  else
  {
    localtime_r(&rawLocal, &resTm);
  }
  return resTm;
}

bool isBirthdayToday(time_t rawLocal)
{
  if (!gBirthdayEnabled)
    return false;

  struct tm localTm = getActiveLocalTm(rawLocal);
  return ((localTm.tm_mon + 1) == gBdayMonth) && (localTm.tm_mday == gBdayDay);
}

void playBirthdayTune()
{
  if (!gSoundEnabled)
    return;

  const int notes[] = {
      262, 262, 294, 262, 349, 330,
      262, 262, 294, 262, 392, 349,
      262, 262, 523, 440, 349, 330, 294,
      466, 466, 440, 349, 392, 349};
  const int durs[] = {
      180, 120, 300, 300, 300, 550,
      180, 120, 300, 300, 300, 550,
      180, 120, 300, 300, 300, 300, 500,
      180, 120, 300, 300, 300, 600};

  const int count = sizeof(notes) / sizeof(notes[0]);
  for (int i = 0; i < count; i++)
  {
    tone(AZTOUCH_BEEPER, notes[i], durs[i]);
    delay(durs[i] + 35);
  }
  noTone(AZTOUCH_BEEPER);
}

void drawBirthdayPopupCard()
{
  const int16_t popW = 288;
  const int16_t popH = 172;
  const int16_t popX = (SCREEN_W - popW) / 2;
  const int16_t popY = 34;

  // Deep midnight-navy card with double gold & magenta festive border
  tft.fillRoundRect(popX, popY, popW, popH, 12, TFT_NAVY);
  tft.drawRoundRect(popX, popY, popW, popH, 12, TFT_GOLD);
  tft.drawRoundRect(popX + 2, popY + 2, popW - 4, popH - 4, 10, TFT_MAGENTA);

  // Decorative confetti & sparkles around the edges (keeping the centre text zone clear)
  const uint16_t confettiCols[] = {TFT_GOLD, TFT_MAGENTA, TFT_CYAN, TFT_GREEN, TFT_ORANGE, TFT_YELLOW};
  for (int i = 0; i < 34; i++)
  {
    int cx = popX + 12 + ((i * 61) % (popW - 24));
    int cy = popY + 10 + ((i * 43) % (popH - 20));

    // Skip the central text zone so lettering stays crisp
    if (cx > popX + 48 && cx < popX + popW - 48 && cy > popY + 66 && cy < popY + 144)
      continue;

    uint16_t col = confettiCols[i % 6];
    if (i % 3 == 0)
    {
      // Tiny diamond / streamer
      tft.fillRect(cx, cy, 4, 2, col);
    }
    else if (i % 3 == 1)
    {
      // 4-point sparkle
      tft.drawPixel(cx, cy, TFT_WHITE);
      tft.drawLine(cx - 2, cy, cx + 2, cy, col);
      tft.drawLine(cx, cy - 2, cx, cy + 2, col);
    }
    else
    {
      tft.fillCircle(cx, cy, 2, col);
    }
  }

  // Left & Right Glossy Balloons with knots and wavy strings
  const int bx[] = {popX + 46, popX + popW - 46};
  const int by[] = {popY + 34, popY + 34};
  const uint16_t bCol[] = {TFT_RED, TFT_CYAN};

  for (int i = 0; i < 2; i++)
  {
    int x = bx[i];
    int y = by[i];

    // Balloon body & subtle border
    tft.fillCircle(x, y, 16, bCol[i]);
    tft.drawCircle(x, y, 16, TFT_WHITE);

    // Glossy shine highlight on upper-left of balloon
    tft.fillCircle(x - 5, y - 6, 3, TFT_WHITE);

    // Balloon knot triangle
    tft.fillTriangle(x - 3, y + 16, x + 3, y + 16, x, y + 20, bCol[i]);

    // Gentle S-curve string
    tft.drawLine(x, y + 20, x - 3, y + 28, TFT_SILVER);
    tft.drawLine(x - 3, y + 28, x + 2, y + 36, TFT_SILVER);
    tft.drawLine(x + 2, y + 36, x - 1, y + 44, TFT_SILVER);
  }

  // Centre Birthday Cake & Lit Candle (between the two balloons)
  int cakeCx = popX + (popW / 2);
  int cakeBaseY = popY + 58;

  // Cake plate
  tft.fillRoundRect(cakeCx - 32, cakeBaseY, 64, 4, 2, TFT_SILVER);

  // Bottom tier (strawberry pink/magenta with white icing trim)
  tft.fillRoundRect(cakeCx - 26, cakeBaseY - 14, 52, 14, 3, TFT_MAGENTA);
  tft.fillRect(cakeCx - 26, cakeBaseY - 14, 52, 4, TFT_WHITE);

  // Top tier (golden sponge with cyan icing trim)
  tft.fillRoundRect(cakeCx - 18, cakeBaseY - 26, 36, 12, 3, TFT_ORANGE);
  tft.fillRect(cakeCx - 18, cakeBaseY - 26, 36, 3, TFT_CYAN);

  // Candle & glowing flame
  tft.fillRect(cakeCx - 2, cakeBaseY - 38, 4, 12, TFT_WHITE);
  tft.drawFastHLine(cakeCx - 2, cakeBaseY - 34, 4, TFT_RED);
  tft.drawFastHLine(cakeCx - 2, cakeBaseY - 30, 4, TFT_RED);

  // Outer orange glow + inner bright yellow flame
  tft.fillCircle(cakeCx, cakeBaseY - 43, 4, TFT_ORANGE);
  tft.fillTriangle(cakeCx - 3, cakeBaseY - 42, cakeCx + 3, cakeBaseY - 42, cakeCx, cakeBaseY - 50, TFT_YELLOW);
  tft.fillCircle(cakeCx, cakeBaseY - 43, 2, TFT_WHITE);

  // Bold Celebration Text with subtle drop shadow
  tft.setFreeFont(nullptr);
  tft.setTextDatum(MC_DATUM);

  tft.setTextColor(TFT_BLACK, TFT_NAVY);
  tft.drawString("HAPPY", cakeCx + 2, popY + 86, 4);
  tft.setTextColor(TFT_GOLD, TFT_NAVY);
  tft.drawString("HAPPY", cakeCx, popY + 84, 4);

  tft.setTextColor(TFT_BLACK, TFT_NAVY);
  tft.drawString("BIRTHDAY!", cakeCx + 2, popY + 118, 4);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("BIRTHDAY!", cakeCx, popY + 116, 4);

  // Subtle footer hint
  tft.setTextColor(TFT_LIGHTGREY, TFT_NAVY);
  tft.drawString("Tap anywhere to close", cakeCx, popY + popH - 13, 1);
  tft.setTextDatum(TL_DATUM);
}

void triggerBirthdayCelebration(bool playSound)
{
  isWeatherPopupOpen = false;
  isBirthdayPopupOpen = true;
  birthdayPopupOpenedMs = millis();
  drawBirthdayPopupCard();
  if (playSound)
  {
    playBirthdayTune();
  }
}

void closeBirthdayCelebration(bool isArrived)
{
  if (!isBirthdayPopupOpen)
    return;

  isBirthdayPopupOpen = false;
  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  drawWeatherBadge();
}

void displayCurrentTimeSprite(time_t rawLocal)
{
  extern portMUX_TYPE gWeatherMux;

  // 1. Decode the top 24px slice of the Maldives sky
  fillSpriteWithMaldivesSlice(topTimeSprite, 0, TOP_BAR_H);

  // 2. Blend a whisper-light translucent tint across y = 0..23 (alpha = 25)
  for (int16_t y = 0; y < TOP_BAR_H; y++)
  {
    for (int16_t x = 0; x < SCREEN_W; x++)
    {
      uint16_t bgPix = topTimeSprite.readPixel(x, y);
      topTimeSprite.drawPixel(x, y, tft.alphaBlend(25, TFT_NAVY, bgPix));
    }
  }
  topTimeSprite.drawFastHLine(0, TOP_BAR_H - 1, SCREEN_W,
                              tft.alphaBlend(45, TFT_DARKCYAN, topTimeSprite.readPixel(SCREEN_W / 2, TOP_BAR_H - 1)));

  const int16_t midY = TOP_BAR_H / 2;
  drawWifiSignalBars(5, midY - 7);

  topTimeSprite.setFreeFont(nullptr);
  topTimeSprite.setTextFont(2);
  topTimeSprite.setTextSize(1);
  topTimeSprite.setTextDatum(ML_DATUM);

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
    topTimeSprite.setTextColor(TFT_NAVY);
    topTimeSprite.drawString(f1Bar, x + 1, midY + 1, 2);
    topTimeSprite.setTextColor(TFT_GOLD);
    topTimeSprite.drawString(f1Bar, x, midY, 2);
  }
  // On your birthday, alternate "HAPPY BIRTHDAY!" every 4 seconds with the status line
  else if (isBirthdayToday(rawLocal) && ((rawLocal / 4) % 2 == 1))
  {
    topTimeSprite.setTextColor(TFT_NAVY);
    topTimeSprite.drawString("HAPPY BIRTHDAY!", x + 1, midY + 1, 2);
    topTimeSprite.setTextColor(TFT_GOLD);
    topTimeSprite.drawString("HAPPY BIRTHDAY!", x, midY, 2);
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

        topTimeSprite.setTextColor(TFT_NAVY);
        topTimeSprite.drawString(dayLabel, x + 1, midY + 1, 2);
        topTimeSprite.setTextColor(TFT_GOLD);
        topTimeSprite.drawString(dayLabel, x, midY, 2);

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
      topTimeSprite.setTextColor(TFT_NAVY);
      topTimeSprite.drawString(errLbl, x + 1, midY + 1, 2);
      topTimeSprite.setTextColor(TFT_ORANGE);
      topTimeSprite.drawString(errLbl, x, midY, 2);
    }
    // 3. Otherwise show clean "29°C Mainly Sunny" weather summary
    else if (gWeatherEnabled && snapTemp.length() > 0 && x < maxTextX)
    {
      topTimeSprite.setTextColor(TFT_NAVY);
      topTimeSprite.drawString(snapTemp, x + 1, midY + 1, 2);
      topTimeSprite.setTextColor(TFT_WHITE);
      topTimeSprite.drawString(snapTemp, x, midY, 2);

      int tempW = topTimeSprite.textWidth(snapTemp, 2);
      topTimeSprite.drawCircle(x + tempW + 3, midY - 3, 2, TFT_NAVY);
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
        topTimeSprite.setTextColor(TFT_NAVY);
        topTimeSprite.drawString(fullSuffix, condX + 1, midY + 1, 2);
        topTimeSprite.setTextColor(TFT_WHITE);
        topTimeSprite.drawString(fullSuffix, condX, midY, 2);
      }
    }
    else if (x < maxTextX)
    {
      String ssidDisp = WiFi.SSID();
      while (ssidDisp.length() > 0 && (x + topTimeSprite.textWidth(ssidDisp, 2)) > maxTextX)
      {
        ssidDisp.remove(ssidDisp.length() - 1);
      }
      topTimeSprite.setTextColor(TFT_NAVY);
      topTimeSprite.drawString(ssidDisp, x + 1, midY + 1, 2);
      topTimeSprite.setTextColor(TFT_WHITE);
      topTimeSprite.drawString(ssidDisp, x, midY, 2);
    }
  }

  topTimeSprite.setTextDatum(TL_DATUM);
  drawSettingsGearIcon(topTimeSprite, SCREEN_W - 13, midY, TFT_WHITE);
  topTimeSprite.pushSprite(0, 0);
}

void initSprites()
{
  topTimeSprite.setColorDepth(16);
  topTimeSprite.createSprite(SCREEN_W, TOP_BAR_H);
  topTimeSprite.setSwapBytes(true);

  countdownFgSprite.setColorDepth(16);
  countdownFgSprite.createSprite(SCREEN_W, COUNTDOWN_H);
  countdownFgSprite.setSwapBytes(true);
}

bool gMdnsOk = false;

void drawModernHeader(const char *title, const char *badgeText)
{
  (void)badgeText; // Unused; kept in signature so existing callers need no changes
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

void drawToggleTile(int16_t tileX, int16_t tileY, int16_t tileW, const char *label, bool isEnabled,
                    const char *onText = "Active", const char *offText = "Off", bool isModeSelector = false,
                    int16_t tileH = 44)
{
  uint16_t cardBorder = isModeSelector ? UI_ACCENT_DK : (isEnabled ? UI_SUCCESS_DK : UI_BORDER);
  tft.fillRoundRect(tileX, tileY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(tileX, tileY, tileW, tileH, 8, cardBorder);

  int16_t topPad = (tileH > 50) ? 7 : 5;
  int16_t subY   = tileY + tileH - 17;

  // Feature title (top-left)
  tft.setFreeFont(nullptr);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString(label, tileX + 10, tileY + topPad, 2);

  // State sub-label (bottom-left)
  uint16_t stateCol = isModeSelector ? UI_ACCENT : (isEnabled ? UI_SUCCESS : UI_TEXT_MUTED);
  tft.setTextColor(stateCol, UI_CARD);
  tft.drawString(isEnabled ? onText : offText, tileX + 10, subY, 1);

  // Modern iOS-style pill toggle switch (bottom-right: 40x18)
  const int16_t swW = 40;
  const int16_t swH = 18;
  const int16_t swX = tileX + tileW - swW - 9;
  const int16_t swY = tileY + tileH - swH - 6;

  uint16_t trackCol  = isModeSelector ? UI_ACCENT_DK : (isEnabled ? UI_SUCCESS_DK : UI_CARD_ALT);
  uint16_t trackEdge = isModeSelector ? UI_ACCENT    : (isEnabled ? UI_SUCCESS    : UI_BORDER);

  tft.fillRoundRect(swX, swY, swW, swH, swH / 2, trackCol);
  tft.drawRoundRect(swX, swY, swW, swH, swH / 2, trackEdge);

  int16_t knobR = 6;
  int16_t knobY = swY + (swH / 2);
  int16_t knobX = isEnabled ? (swX + swW - knobR - 3) : (swX + knobR + 3);
  tft.fillCircle(knobX, knobY, knobR, TFT_WHITE);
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

void showWebUpdateInfoScreen(bool mdnsOk)
{
  drawModernHeader("Change Settings");

  String ipUrl = "http://" + WiFi.localIP().toString();
  String mdnsUrl = "http://" + String(otaHostname) + ".local";

  // Left: Crisp 104x104 QR code card (x = 10..114, y = 38..142)
  drawQrCodeCard(10, 38, 104, ipUrl);

  // Right: Word-wrapped paragraph + spacer + aligned cyan URLs with centered "or" (x = 124..312)
  const int16_t rx = 124;
  const int16_t maxW = SCREEN_W - rx - 8;

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, UI_BG);

  String para = "Scan QR, or browse to one of the following URLs on your PC/Phone:";
  int16_t curY = 38;
  String line = "";
  int start = 0;
  while (start < (int)para.length())
  {
    int sp = para.indexOf(' ', start);
    String word = (sp < 0) ? para.substring(start) : para.substring(start, sp);
    String testLine = (line.length() == 0) ? word : (line + " " + word);

    if (tft.textWidth(testLine, 2) <= maxW)
    {
      line = testLine;
    }
    else
    {
      tft.drawString(line, rx, curY, 2);
      curY += 18;
      line = word;
    }
    if (sp < 0) break;
    start = sp + 1;
  }
  if (line.length() > 0)
  {
    tft.drawString(line, rx, curY, 2);
    curY += 26; // Extra spacer between "or browse to:" and the URLs underneath
  }

  // Both hyperlinks left-aligned at urlX in sky-cyan; "or" centered between them
  const int16_t urlX = rx + 8;
  tft.setTextColor(UI_ACCENT, UI_BG);
  tft.drawString(ipUrl, urlX, curY, 2);

  if (mdnsOk)
  {
    int maxUrlW = max(tft.textWidth(ipUrl, 2), tft.textWidth(mdnsUrl, 2));
    int16_t midUrlX = urlX + (maxUrlW / 2);

    tft.setTextDatum(TC_DATUM);
    tft.setTextColor(UI_TEXT_MUTED, UI_BG);

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(UI_ACCENT, UI_BG);
    tft.drawString(mdnsUrl, urlX, curY + 18, 2);
  }

  // Full-width Wi-Fi network requirement strip (y = 154..180, 26px tall)
  const int16_t bannerY = 154;
  const int16_t bannerH = 26;
  tft.fillRoundRect(10, bannerY, SCREEN_W - 20, bannerH, 6, UI_CARD_ALT);
  tft.drawRoundRect(10, bannerY, SCREEN_W - 20, bannerH, 6, UI_BORDER);

//  tft.fillCircle(20, bannerY + (bannerH / 2), 3, TFT_GOLD);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_GOLD, UI_CARD_ALT);
  const char *prefix = "WiFi must be connected to ";
  tft.drawString(prefix, 29, bannerY + (bannerH / 2), 2);

  int16_t ssidX = 29 + tft.textWidth(prefix, 2);
  int16_t maxSsidW = (SCREEN_W - 16) - ssidX;
  String ssidDisp = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : "Not connected";
  if (tft.textWidth(ssidDisp, 2) > maxSsidW)
  {
    while (ssidDisp.length() > 3 && tft.textWidth(ssidDisp + "..", 2) > maxSsidW)
    {
      ssidDisp.remove(ssidDisp.length() - 1);
    }
    ssidDisp += "..";
  }
  tft.setTextColor(TFT_WHITE, UI_CARD_ALT);
  tft.drawString(ssidDisp, ssidX, bannerY + (bannerH / 2), 2);
  tft.setTextDatum(TL_DATUM);

  // Bottom divider
  const int16_t backX = 224;
  const int16_t btnY  = 197;
  const int16_t backW = 86;
  const int16_t btnH  = 34;
  tft.drawFastHLine(10, 189, SCREEN_W - 20, UI_BORDER);

  // Bottom-left unboxed, greyed-out 8-tooth Settings cog aligned with Back button (cx = 24, cy = 214)
  {
    int16_t cx = 24;
    int16_t cy = btnY + (btnH / 2);
    for (int t = 0; t < 8; t++)
    {
      float rad = (t * 45.0f) * 0.01745329f;
      int16_t tx = cx + (int16_t)roundf(cosf(rad) * 11.5f);
      int16_t ty = cy + (int16_t)roundf(sinf(rad) * 11.5f);
      tft.fillCircle(tx, ty, 3, UI_TEXT_MUTED);
    }
    tft.fillCircle(cx, cy, 10, UI_TEXT_MUTED);
    tft.drawCircle(cx, cy, 7, UI_BORDER);
    tft.fillCircle(cx, cy, 4, UI_BG);
    tft.drawCircle(cx, cy, 4, UI_BORDER);
  }

  // Bottom-right Back button
  drawModernButton(backX, btnY, backW, btnH, "Back", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);

  unsigned long openedAt = millis();
  bool wasTouching = true;
  uint16_t tx, ty;

  // Silent 10-minute (600,000 ms) timeout
  while (millis() - openedAt < 600000UL)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) &&
          ty >= btnY && ty <= (btnY + btnH))
      {
        playBeep(440, 60);
        break;
      }
    }
    wasTouching = touching;
    delay(25);
  }
}

void drawWeather3WayTile(int16_t x, int16_t y, int16_t w, int16_t h)
{
  // Mode 0 = mm, Mode 1 = %, Mode 2 = Off
  int mode = !gWeatherEnabled ? 2 : (gRainAsPercent ? 1 : 0);
  uint16_t borderCol = UI_ACCENT;
  uint16_t badgeCol  = (mode == 2) ? UI_TEXT_MUTED : ((mode == 1) ? UI_ACCENT : UI_SUCCESS);
  uint16_t dropCol   = (mode == 2) ? UI_TEXT_MUTED : UI_ACCENT;
  uint16_t dropFill  = (mode == 2) ? UI_CARD_ALT : 0x0A4F; // Deep translucent ocean fill
  const char *badge  = (mode == 2) ? "Off" : ((mode == 1) ? "%" : "mm");

  tft.fillRoundRect(x, y, w, h, 8, UI_CARD);
  tft.drawRoundRect(x, y, w, h, 8, borderCol);

  int16_t cx = x + (w / 2);
  int16_t tipY = y + 9;
  int16_t bulbY = y + 29;
  int16_t r = 11;

  // Deep interior fill + bright anti-aliased cyan rim
  tft.fillTriangle(cx, tipY + 2, cx - r + 2, bulbY - 1, cx + r - 2, bulbY - 1, dropFill);
  tft.fillSmoothCircle(cx, bulbY, r - 2, dropFill, UI_CARD);

  tft.drawWideLine(cx, tipY, cx - r, bulbY - 2, 2.2f, dropCol, UI_CARD);
  tft.drawWideLine(cx, tipY, cx + r, bulbY - 2, 2.2f, dropCol, UI_CARD);
  tft.drawSmoothArc(cx, bulbY, r, r - 2, 285, 75, dropCol, UI_CARD, true);

  if (mode == 2)
  {
    tft.drawWideLine(x + 13, y + 11, x + w - 13, y + 37, 2.5f, UI_DANGER, UI_CARD);
  }
  else
  {
    // Crisp curved specular highlight on lower-right curve
    tft.drawSmoothArc(cx, bulbY, r - 4, r - 5, 295, 355, TFT_WHITE, dropFill, true);
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(badgeCol, UI_CARD);
  tft.drawString(badge, cx, y + h - 11, 2);
  tft.setTextDatum(TL_DATUM);
}

void drawSystemMonitorTile(int16_t x, int16_t y, int16_t w, int16_t h)
{
  tft.fillRoundRect(x, y, w, h, 8, UI_CARD);
  tft.drawRoundRect(x, y, w, h, 8, UI_ACCENT);

  int16_t cx = x + (w / 2);
  int16_t bx = cx - 18;
  int16_t by = y + 9;
  int16_t bw = 36;
  int16_t bh = 30;

  // Bright visible monitor bezel + dark CRT glass interior
  tft.fillRoundRect(bx, by, bw, bh, 4, 0x0841);
  tft.drawRoundRect(bx, by, bw, bh, 4, TFT_SILVER);
  tft.drawRoundRect(bx + 1, by + 1, bw - 2, bh - 2, 3, 0x4A69);

  // Subtle oscilloscope grid lines
  tft.drawFastHLine(bx + 3, by + (bh / 2), bw - 6, 0x1924);
  tft.drawFastVLine(cx, by + 3, bh - 6, 0x1924);

  // Crisp green ECG / telemetry trace
  const int8_t pts[] = {15, 15, 7, 23, 10, 18, 15};
  for (int i = 0; i < 6; i++)
  {
    int16_t x0 = bx + 4 + (i * 28) / 6;
    int16_t x1 = bx + 4 + ((i + 1) * 28) / 6;
    tft.drawWideLine(x0, by + pts[i], x1, by + pts[i + 1], 1.8f, UI_SUCCESS, 0x0841);
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString("System", cx, y + h - 11, 2);
  tft.setTextDatum(TL_DATUM);
}

void drawAudioToggleTile(int16_t x, int16_t y, int16_t w, int16_t h)
{
  uint16_t borderCol = UI_ACCENT;
  uint16_t badgeCol  = gSoundEnabled ? UI_SUCCESS : UI_TEXT_MUTED;
  uint16_t spkCol    = gSoundEnabled ? TFT_WHITE : UI_TEXT_MUTED;

  tft.fillRoundRect(x, y, w, h, 8, UI_CARD);
  tft.drawRoundRect(x, y, w, h, 8, borderCol);

  int16_t cx = x + (w / 2);
  int16_t cy = y + 23;

  // Speaker body & cone
  tft.fillRoundRect(cx - 15, cy - 5, 7, 11, 2, spkCol);
  tft.fillTriangle(cx - 9, cy - 5, cx - 9, cy + 5, cx - 1, cy - 12, spkCol);
  tft.fillTriangle(cx - 9, cy + 5, cx - 1, cy - 12, cx - 1, cy + 12, spkCol);

  if (gSoundEnabled)
  {
    tft.drawSmoothArc(cx - 1, cy, 8, 6, 225, 315, UI_ACCENT, UI_CARD, true);
    tft.drawSmoothArc(cx - 1, cy, 13, 11, 225, 315, TFT_WHITE, UI_CARD, true);
    tft.drawSmoothArc(cx - 1, cy, 18, 16, 230, 310, UI_ACCENT, UI_CARD, true);
  }
  else
  {
    tft.drawWideLine(cx + 3, cy - 6, cx + 14, cy + 6, 2.5f, UI_DANGER, UI_CARD);
    tft.drawWideLine(cx + 3, cy + 6, cx + 14, cy - 6, 2.5f, UI_DANGER, UI_CARD);
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(badgeCol, UI_CARD);
  tft.drawString(gSoundEnabled ? "On" : "Muted", cx, y + h - 11, 2);
  tft.setTextDatum(TL_DATUM);
}

void drawSettingsIconRows(int16_t topRowY, int16_t botRowY, int16_t tileW, int16_t tileH, int16_t gap)
{
  const int16_t c0 = 10;
  const int16_t c1 = c0 + (tileW + gap) * 1;
  const int16_t c2 = c0 + (tileW + gap) * 2;
  const int16_t c3 = c0 + (tileW + gap) * 3;
  const int16_t lblOffset = tileH - 11;

  // Top Col 0: Rain / Weather 3-way toggle
  drawWeather3WayTile(c0, topRowY, tileW, tileH);

  // Top Col 1: ISS Tracker (true angled solar panels + pressurized modules)
  tft.fillRoundRect(c1, topRowY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(c1, topRowY, tileW, tileH, 8, UI_ACCENT);
  {
    int16_t cx = c1 + (tileW / 2);
    int16_t cy = topRowY + 24;

    // Helper to draw a rotated solar array wing perpendicular to the main truss
    auto drawAngledPanel = [&](int16_t px, int16_t py) {
      // Filled blue quad + crisp bright border
      tft.fillTriangle(px - 6, py - 3, px - 2, py - 7, px + 6, py + 3, 0x1B9F);
      tft.fillTriangle(px - 6, py - 3, px + 6, py + 3, px + 2, py + 7, 0x1B9F);
      tft.drawLine(px - 6, py - 3, px - 2, py - 7, 0x7FFF);
      tft.drawLine(px - 2, py - 7, px + 6, py + 3, 0x7FFF);
      tft.drawLine(px + 6, py + 3, px + 2, py + 7, 0x7FFF);
      tft.drawLine(px + 2, py + 7, px - 6, py - 3, 0x7FFF);
      // Center cell divider
      tft.drawLine(px - 4, py - 5, px + 4, py + 5, 0x039B);
      tft.drawLine(px - 2, py + 2, px + 2, py - 2, 0x7FFF);
    };

    // Main diagonal truss (bottom-left to top-right)
    tft.drawWideLine(cx - 17, cy + 11, cx + 17, cy - 11, 2.2f, TFT_SILVER, UI_CARD);

    // 4 angled solar panels perpendicular to truss
    drawAngledPanel(cx - 16, cy + 2);
    drawAngledPanel(cx - 8,  cy + 11);
    drawAngledPanel(cx + 8,  cy - 11);
    drawAngledPanel(cx + 16, cy - 2);

    // Central pressurized habitat modules (cylindrical core + gold radiator)
    tft.drawWideLine(cx - 5, cy - 5, cx + 5, cy + 5, 4.5f, TFT_WHITE, UI_CARD);
    tft.drawWideLine(cx - 3, cy + 2, cx + 3, cy - 2, 4.0f, TFT_GOLD, TFT_WHITE);

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("ISS", cx, topRowY + lblOffset, 2);
  }

  // Top Col 2: Planets & Moon (3D shaded Saturn + curved elliptical rings)
  tft.fillRoundRect(c2, topRowY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(c2, topRowY, tileW, tileH, 8, UI_ACCENT);
  {
    int16_t cx = c2 + (tileW / 2) - 1;
    int16_t cy = topRowY + 24;

    for (int a = 180; a <= 360; a += 6)
    {
      float r1 = a * 0.01745329f;
      float r2 = (a + 6) * 0.01745329f;
      int16_t x1 = cx + (int16_t)roundf(cosf(r1) * 19.0f - sinf(r1) * 5.0f);
      int16_t y1 = cy + (int16_t)roundf(cosf(r1) * -7.0f + sinf(r1) * 6.0f);
      int16_t x2 = cx + (int16_t)roundf(cosf(r2) * 19.0f - sinf(r2) * 5.0f);
      int16_t y2 = cy + (int16_t)roundf(cosf(r2) * -7.0f + sinf(r2) * 6.0f);
      tft.drawWideLine(x1, y1, x2, y2, 2.2f, 0xC618, UI_CARD);
    }

    tft.fillSmoothCircle(cx, cy, 10, TFT_GOLD, UI_CARD);
    tft.fillSmoothCircle(cx - 2, cy - 2, 7, 0xFFE8, TFT_GOLD);
    tft.drawSmoothArc(cx, cy, 10, 8, 300, 90, 0xB3A0, TFT_GOLD, true);

    for (int a = 0; a < 180; a += 6)
    {
      float r1 = a * 0.01745329f;
      float r2 = (a + 6) * 0.01745329f;
      int16_t x1 = cx + (int16_t)roundf(cosf(r1) * 19.0f - sinf(r1) * 5.0f);
      int16_t y1 = cy + (int16_t)roundf(cosf(r1) * -7.0f + sinf(r1) * 6.0f);
      int16_t x2 = cx + (int16_t)roundf(cosf(r2) * 19.0f - sinf(r2) * 5.0f);
      int16_t y2 = cy + (int16_t)roundf(cosf(r2) * -7.0f + sinf(r2) * 6.0f);
      tft.drawWideLine(x1, y1, x2, y2, 2.2f, TFT_WHITE, TFT_GOLD);
    }

    tft.fillSmoothCircle(cx + 15, cy + 9, 2, TFT_SILVER, UI_CARD);

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("Planets", cx + 1, topRowY + lblOffset, 2);
  }

  // Top Col 3: Audio On/Off
  drawAudioToggleTile(c3, topRowY, tileW, tileH);

  // Bottom Col 0: Setup Cog
  tft.fillRoundRect(c0, botRowY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(c0, botRowY, tileW, tileH, 8, UI_ACCENT);
  {
    int16_t cx = c0 + (tileW / 2);
    int16_t cy = botRowY + 23;
    for (int t = 0; t < 8; t++)
    {
      float rad = (t * 45.0f) * 0.01745329f;
      int16_t tx = cx + (int16_t)roundf(cosf(rad) * 12.0f);
      int16_t ty = cy + (int16_t)roundf(sinf(rad) * 12.0f);
      tft.fillSmoothCircle(tx + 1, ty + 1, 3, 0x4228, UI_CARD);
      tft.fillSmoothCircle(tx, ty, 3, TFT_SILVER, UI_CARD);
    }
    tft.fillSmoothCircle(cx + 1, cy + 1, 11, 0x4228, UI_CARD);
    tft.fillSmoothCircle(cx, cy, 11, TFT_SILVER, UI_CARD);
    tft.drawSmoothArc(cx, cy, 11, 9, 110, 260, TFT_WHITE, TFT_SILVER, true);
    tft.fillSmoothCircle(cx, cy, 5, UI_CARD, TFT_SILVER);
    tft.drawSmoothArc(cx, cy, 6, 5, 0, 360, 0x6B4D, UI_CARD, true);

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("Setup", cx, botRowY + lblOffset, 2);
  }

  // Bottom Col 1: Wi-Fi Setup
  tft.fillRoundRect(c1, botRowY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(c1, botRowY, tileW, tileH, 8, UI_ACCENT);
  {
    int16_t cx = c1 + (tileW / 2);
    int16_t by = botRowY + 34;
    tft.fillSmoothCircle(cx, by, 3, TFT_WHITE, UI_CARD);
    tft.drawSmoothArc(cx, by, 9,  7,  135, 225, UI_ACCENT, UI_CARD, true);
    tft.drawSmoothArc(cx, by, 15, 13, 135, 225, TFT_WHITE, UI_CARD, true);
    tft.drawSmoothArc(cx, by, 21, 19, 135, 225, UI_ACCENT, UI_CARD, true);
    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("Wi-Fi", cx, botRowY + lblOffset, 2);
  }

  // Bottom Col 2: System Monitor
  drawSystemMonitorTile(c2, botRowY, tileW, tileH);

  // Bottom Col 3: F1 Hub (distinct two-tier F1 emblem + dark cutout + "1" slash)
  tft.fillRoundRect(c3, botRowY, tileW, tileH, 8, UI_CARD);
  tft.drawRoundRect(c3, botRowY, tileW, tileH, 8, UI_ACCENT);
  {
    int16_t cx = c3 + (tileW / 2);
    int16_t cy = botRowY + 25;

    // Checkered flag badge in top-right corner
    int16_t fx = c3 + tileW - 17;
    int16_t fy = botRowY + 4;
    for (int r = 0; r < 3; r++)
    {
      for (int c = 0; c < 4; c++)
      {
        uint16_t sq = ((r + c) % 2 == 0) ? TFT_WHITE : UI_CARD_ALT;
        tft.fillRect(fx + c * 3, fy + r * 3, 3, 3, sq);
      }
    }

    // 1. Upper swept "F" top bar (angled left leg + horizontal top bar)
    tft.fillTriangle(cx - 21, cy + 6, cx - 12, cy - 6, cx - 16, cy + 6, UI_DANGER);
    tft.fillTriangle(cx - 12, cy - 6, cx - 8,  cy - 6, cx - 16, cy + 6, UI_DANGER);
    tft.fillTriangle(cx - 12, cy - 6, cx + 13, cy - 6, cx + 10, cy - 3, UI_DANGER);
    tft.fillTriangle(cx - 12, cy - 6, cx + 10, cy - 3, cx - 14, cy - 3, UI_DANGER);

    // 2. Lower inner "F" middle bar (separated by a clean 2px dark gap)
    tft.fillTriangle(cx - 13, cy + 6, cx - 9, cy + 0, cx - 9, cy + 6, UI_DANGER);
    tft.fillTriangle(cx - 9,  cy + 0, cx + 8, cy + 0, cx + 5, cy + 3, UI_DANGER);
    tft.fillTriangle(cx - 9,  cy + 0, cx + 5, cy + 3, cx - 11, cy + 3, UI_DANGER);

    // 3. Diagonal "1" slash on the right (separated by clean dark gap)
    tft.fillTriangle(cx + 9,  cy + 6, cx + 16, cy - 6, cx + 21, cy - 6, UI_DANGER);
    tft.fillTriangle(cx + 9,  cy + 6, cx + 21, cy - 6, cx + 14, cy + 6, UI_DANGER);

    tft.setFreeFont(nullptr);
    tft.setTextFont(2);
    tft.setTextSize(1);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString("F1 Hub", cx, botRowY + lblOffset, 2);
  }

  tft.setTextDatum(TL_DATUM);
}

void drawConfigScreenBase(bool mdnsOk,
                          int16_t topRowY, int16_t botRowY, int16_t tileW, int16_t tileH, int16_t gap,
                          int16_t startX, int16_t startW, int16_t btnY, int16_t btnH)
{
  (void)mdnsOk;
  drawModernHeader("Status");

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString("v" + String(FW_VERSION), SCREEN_W - 10, 14, 2);

  // Compact single-row Destination & Departure Banner (y = 34..74)
  const int16_t cardX = 10, cardY = 34, cardW = SCREEN_W - 20, cardH = 40;
  const int16_t midY = cardY + (cardH / 2);
  tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, UI_CARD_ALT);
  tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, UI_BORDER);

  // Left: Palm tree icon + Destination name
  int16_t px = cardX + 16;
  int16_t py = midY + 7;
  tft.drawWideLine(px, py, px - 2, py - 11, 2.5f, 0xCA20, UI_CARD_ALT);
  tft.drawWideLine(px - 2, py - 11, px - 9, py - 8, 2.0f, UI_SUCCESS, UI_CARD_ALT);
  tft.drawWideLine(px - 2, py - 11, px + 6, py - 9, 2.0f, UI_SUCCESS, UI_CARD_ALT);
  tft.drawWideLine(px - 2, py - 11, px - 7, py - 15, 2.0f, 0x05E0, UI_CARD_ALT);
  tft.drawWideLine(px - 2, py - 11, px + 5, py - 15, 2.0f, 0x05E0, UI_CARD_ALT);

  // Right: Calendar icon + Departure Date & Time
  const char *monNames[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char whenBuf[28];
  snprintf(whenBuf, sizeof(whenBuf), "%02d %s %s %s:%s",
           atoi(gDay), monNames[constrain(atoi(gMonth) - 1, 0, 11)], gYear, gHour, gMins);
  String whenStr = String(whenBuf);

  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(TFT_GOLD, UI_CARD_ALT);
  tft.drawString(whenStr, cardX + cardW - 10, midY, 2);

  int16_t whenW = tft.textWidth(whenStr, 2);
  int16_t calX = cardX + cardW - 10 - whenW - 18;
  int16_t calY = midY - 7;
  tft.drawRoundRect(calX, calY, 13, 14, 2, TFT_GOLD);
  tft.fillRect(calX + 1, calY + 1, 11, 4, TFT_GOLD);
  tft.drawPixel(calX + 4, calY + 8, TFT_WHITE);
  tft.drawPixel(calX + 8, calY + 8, TFT_WHITE);
  tft.drawPixel(calX + 4, calY + 11, TFT_WHITE);
  tft.drawPixel(calX + 8, calY + 11, TFT_WHITE);

  // Fit destination cleanly between palm icon and calendar icon
  int16_t destX = cardX + 30;
  int16_t maxDestW = (calX - 8) - destX;
  String destDisp = String(gWhere);
  if (tft.textWidth(destDisp, 2) > maxDestW)
  {
    while (destDisp.length() > 3 && tft.textWidth(destDisp + "..", 2) > maxDestW)
    {
      destDisp.remove(destDisp.length() - 1);
    }
    destDisp += "..";
  }
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD_ALT);
  tft.drawString(destDisp, destX, midY, 2);

  // 2x4 Larger Anti-Aliased Icon Grid + Right-Side Start Button
  drawSettingsIconRows(topRowY, botRowY, tileW, tileH, gap);
  drawModernButton(startX, btnY, startW, btnH, "Start", UI_SUCCESS_DK, UI_SUCCESS, TFT_WHITE);
  tft.setTextDatum(TL_DATUM);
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

bool areWeConfiguring(bool mdnsOk)
{
  unsigned long startAt = millis();
  bool triggered = false;
  bool exitNow = false;
  bool wasTouching = true;

  const int16_t tileW = 54, tileH = 68, gap = 6;
  const int16_t topRowY = 78, botRowY = 152;
  const int16_t startX = 252, startW = 58, btnY = topRowY, btnH = (botRowY + tileH) - topRowY;

  drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);

  uint16_t tx, ty;
  while ((millis() - startAt < 120000UL) && !triggered && !exitNow)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= startX && tx <= (startX + startW) && ty >= btnY && ty <= (btnY + btnH))
      {
        playBeep(880, 60);
        exitNow = true;
      }
      else if (ty >= topRowY && ty <= (topRowY + tileH))
      {
        int colIdx = -1;
        for (int i = 0; i < 4; i++)
        {
          int16_t ix = 10 + i * (tileW + gap);
          if (tx >= ix && tx <= (ix + tileW)) { colIdx = i; break; }
        }

        if (colIdx == 0)
        {
          if (gWeatherEnabled && !gRainAsPercent) gRainAsPercent = true;
          else if (gWeatherEnabled && gRainAsPercent) gWeatherEnabled = false;
          else { gWeatherEnabled = true; gRainAsPercent = false; }

          prefs.begin("hol", false);
          prefs.putBool("wxen", gWeatherEnabled);
          prefs.putBool("rainpct", gRainAsPercent);
          prefs.end();

          drawWeather3WayTile(10, topRowY, tileW, tileH);
          playBeep(gWeatherEnabled ? 880 : 440, 80);
          startAt = millis();
        }
        else if (colIdx == 1)
        {
          playBeep(1047, 60);
          openIssTrackerScreen();
          drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);
          startAt = millis();
          wasTouching = true;
        }
        else if (colIdx == 2)
        {
          playBeep(1175, 60);
          openPlanetsTrackerScreen();
          drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);
          startAt = millis();
          wasTouching = true;
        }
        else if (colIdx == 3)
        {
          gSoundEnabled = !gSoundEnabled;
          LcarsAudio::setEnabled(gSoundEnabled);

          prefs.begin("hol", false);
          prefs.putBool("sound", gSoundEnabled);
          prefs.end();

          drawAudioToggleTile(10 + 3 * (tileW + gap), topRowY, tileW, tileH);
          if (gSoundEnabled) playBeep(1047, 70);
          startAt = millis();
        }
      }
      else if (ty >= botRowY && ty <= (botRowY + tileH))
      {
        int colIdx = -1;
        for (int i = 0; i < 4; i++)
        {
          int16_t ix = 10 + i * (tileW + gap);
          if (tx >= ix && tx <= (ix + tileW)) { colIdx = i; break; }
        }

        if (colIdx == 0)
        {
          playBeep(880, 60);
          showWebUpdateInfoScreen(mdnsOk);
          drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);
          startAt = millis();
          wasTouching = true;
        }
        else if (colIdx == 1)
        {
          playBeep(880, 60);
          triggered = true;
        }
        else if (colIdx == 2)
        {
          playBeep(1319, 60);
          showSystemMonitorScreen();
          drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);
          startAt = millis();
          wasTouching = true;
        }
        else if (colIdx == 3)
        {
          playBeep(1397, 60);
          openF1HubScreen();
          drawConfigScreenBase(mdnsOk, topRowY, botRowY, tileW, tileH, gap, startX, startW, btnY, btnH);
          startAt = millis();
          wasTouching = true;
        }
      }
    }
    wasTouching = touching;
    delay(25);
  }

  tft.fillScreen(TFT_BLACK);
  return triggered;
}

void drawStaticBackgroundImage()
{
  TJpgDec.setCallback(tftOutputMainBg);
  TJpgDec.drawJpg(0, BG_IMAGE_Y, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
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
  TJpgDec.drawJpg(0, BG_IMAGE_Y - screenY, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
  gSliceSpritePtr = nullptr;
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

  // Full 320px width matches fillSpriteWithMaldivesSlice() 1:1 with zero X shift
  TFT_eSprite bannerSpr = TFT_eSprite(&tft);
  bannerSpr.setColorDepth(16);
  if (bannerSpr.createSprite(SCREEN_W, boxH))
  {
    fillSpriteWithMaldivesSlice(bannerSpr, boxY, boxH);

    if (useSmooth)
      bannerSpr.loadFont(NotoSansBold36);
    else
    {
      bannerSpr.setFreeFont(&FreeSansBold12pt7b);
      bannerSpr.setTextSize(1);
    }

    bannerSpr.setTextDatum(MC_DATUM);
    int16_t cx = SCREEN_W / 2;
    int16_t cy = (boxH / 2) + 1;

    bannerSpr.setTextColor(0x0008, TFT_BLACK);
    bannerSpr.drawString(labelText, cx + 2, cy + 2);
    bannerSpr.drawString(labelText, cx + 1, cy + 1);

    bannerSpr.setTextColor(gF1ModeEnabled ? TFT_WHITE : (isArrived ? TFT_GOLD : TFT_WHITE), TFT_BLACK);
    bannerSpr.drawString(labelText, cx, cy);

    if (useSmooth)
      bannerSpr.unloadFont();

    bannerSpr.pushSprite(0, boxY);
    bannerSpr.deleteSprite();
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
enum PrefStatus
{
  PREF_NOT_CONFIGURED,
  PREF_INVALID,
  PREF_VALID
};

PrefStatus gPrefStatus = PREF_NOT_CONFIGURED;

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
  prefs.begin("hol", false);

  String hour = prefs.getString("hour", "");
  String mins = prefs.getString("mins", "");
  String day = prefs.getString("day", "");
  String month = prefs.getString("month", "");
  String year = prefs.getString("year", "");
  String where = prefs.getString("where", "");
  String homeWhere = prefs.getString("homewhere", "");

  gWeatherEnabled = prefs.getBool("wxen", true);
  gRainAsPercent = prefs.getBool("rainpct", false);
  gSoundEnabled = prefs.getBool("sound", true);
  gIslandPlusOne = prefs.getBool("islplus1", false);
  gScreensaverEnabled = prefs.getBool("screensaver", true);
  gDimmerEnabled = prefs.getBool("dim", true);
  gBirthdayEnabled = prefs.getBool("birthday.celebrate", false);
  gBdayMonth = prefs.getInt("birthday.month", 1);
  gBdayDay = prefs.getInt("birthday.day", 1);
  gLastCelebratedBdayYear = prefs.getInt("bdayyr", -1);
  gF1ModeEnabled = prefs.getBool("f1mode", false);

  prefs.end();

  hour.trim();
  mins.trim();
  day.trim();
  month.trim();
  year.trim();
  where.trim();
  homeWhere.trim();

  if (homeWhere.length() == 0)
  {
    homeWhere = "Croydon";
  }

  // First boot or empty preferences: populate sensible defaults
  if (hour.length() == 0 || day.length() == 0 || month.length() == 0 || year.length() == 0)
  {
    Serial.println("Preferences empty or incomplete, loading defaults...");
    hour = "10";
    mins = "00";
    day = "05";
    month = "12";
    year = "2026";
    if (where.length() == 0)
      where = "Horubadhoo";

    prefs.begin("hol", false);
    prefs.putString("hour", hour);
    prefs.putString("mins", mins);
    prefs.putString("day", day);
    prefs.putString("month", month);
    prefs.putString("year", year);
    prefs.putString("where", where);
    prefs.putString("homewhere", homeWhere);
    prefs.putBool("wxen", gWeatherEnabled);
    prefs.putBool("rainpct", gRainAsPercent);
    prefs.putBool("sound", gSoundEnabled);
    prefs.putBool("islplus1", gIslandPlusOne);
    prefs.putBool("screensaver", gScreensaverEnabled);
    prefs.putBool("dim", gDimmerEnabled);
    prefs.putBool("birthday.celebrate", gBirthdayEnabled);
    prefs.putInt("birthday.month", gBdayMonth);
    prefs.putInt("birthday.day", gBdayDay);
    prefs.putBool("f1mode", gF1ModeEnabled);
    prefs.end();
  }

  int h = hour.toInt();
  int m = mins.toInt();
  int d = day.toInt();
  int mo = month.toInt();
  int y = year.toInt();

  if (!isValidDateTime(h, m, d, mo, y))
  {
    Serial.println("Corrupted date in NVS! Falling back to default 05/12/2026 10:00");
    h = 10;
    m = 0;
    d = 5;
    mo = 12;
    y = 2026;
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

  prefs.begin("wifi5", false);
  for (int i = 0; i < MAX_WIFI_SLOTS; i++)
  {
    String s = prefs.getString(("s" + String(i)).c_str(), "");
    String p = prefs.getString(("p" + String(i)).c_str(), "");
    if (s.length() > 0 && s != ssid && count < (MAX_WIFI_SLOTS - 1))
    {
      ssids[count] = s;
      passes[count] = p;
      count++;
    }
  }

  // Place newest/most-recently-used network at Slot 0
  prefs.putString("s0", ssid);
  prefs.putString("p0", pass);
  for (int i = 0; i < count; i++)
  {
    prefs.putString(("s" + String(i + 1)).c_str(), ssids[i]);
    prefs.putString(("p" + String(i + 1)).c_str(), passes[i]);
  }
  for (int i = count + 1; i < MAX_WIFI_SLOTS; i++)
  {
    prefs.remove(("s" + String(i)).c_str());
    prefs.remove(("p" + String(i)).c_str());
  }
  prefs.end();
  Serial.printf("[WIFI] Saved '%s' to 5-slot roaming list (%d total)\n", ssid.c_str(), count + 1);
}

int loadSavedWifiSlots(WiFiMulti &wmMulti, String &summaryLabel)
{
  int count = 0;
  String firstSsid = "";

  prefs.begin("wifi5", false);
  for (int i = 0; i < MAX_WIFI_SLOTS; i++)
  {
    String s = prefs.getString(("s" + String(i)).c_str(), "");
    String p = prefs.getString(("p" + String(i)).c_str(), "");
    if (s.length() > 0)
    {
      wmMulti.addAP(s.c_str(), (p.length() > 0) ? p.c_str() : nullptr);
      if (count == 0)
        firstSsid = s;
      count++;
    }
  }
  prefs.end();

  // Auto-migrate existing single WiFiManager credential on first boot
  if (count == 0)
  {
    wifi_config_t conf;
    if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK)
    {
      const char *legacySsid = reinterpret_cast<const char *>(conf.sta.ssid);
      const char *legacyPass = reinterpret_cast<const char *>(conf.sta.password);
      if (legacySsid[0] != '\0')
      {
        firstSsid = String(legacySsid);
        String passStr = String(legacyPass);
        saveWifiSlot(firstSsid, passStr);
        wmMulti.addAP(firstSsid.c_str(), (passStr.length() > 0) ? passStr.c_str() : nullptr);
        count = 1;
      }
    }
  }

  if (count == 0)
    summaryLabel = "";
  else if (count == 1)
    summaryLabel = firstSsid;
  else
    summaryLabel = String(count) + " saved networks";

  return count;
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

void updateBootStepRow(int rowIndex, BootStepState state, const String &line1, const String &line2 = "")
{
  static BootStepState lastState[2] = {(BootStepState)-1, (BootStepState)-1};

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

  // Only redraw the card background & icon when the row's state changes
  if (rowIndex < 0 || rowIndex > 1 || lastState[rowIndex] != state)
  {
    if (rowIndex >= 0 && rowIndex <= 1)
    {
      lastState[rowIndex] = state;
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
  drawModernHeader("Startup");

  // Show current firmware version right-aligned in Font 2 (matching "Starting Up")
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

  // Bottom divider & subtle touch hint matching the configuration screens
  tft.drawFastHLine(10, 192, SCREEN_W - 20, UI_BORDER);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString("Touch & hold screen for Settings", SCREEN_W / 2, 214, 2);
  tft.setTextDatum(TL_DATUM);
}

void drawPortalStepRow(int stepNum, int y, const char *title, const char *highlight, const char *suffix = "")
{
  // Circular step badge
  tft.fillCircle(26, y + 10, 10, UI_ACCENT_DK);
  tft.drawCircle(26, y + 10, 10, UI_ACCENT);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, UI_ACCENT_DK);
  tft.drawString(String(stepNum), 26, y + 10, 2);

  // Step instruction text
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.setCursor(44, y + 2);
  tft.print(title);

  if (highlight != nullptr && highlight[0] != '\0')
  {
    tft.setTextColor(UI_ACCENT, UI_CARD);
    tft.print(highlight);
  }
  if (suffix != nullptr && suffix[0] != '\0')
  {
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.print(suffix);
  }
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
    String err = "Bad date/time: " + hour + ":" + mins + " " + day + "/" + month + "/" + year;
    showScreenError("INVALID INPUT", err.c_str(), true, 4000);
    return;
  }

  if (!prefs.begin("hol", false))
  {
    showScreenError("STORAGE ERROR", "Failed to open NVS flash for saving!", true, 4000);
    return;
  }

  prefs.putString("hour", hour);
  prefs.putString("mins", mins);
  prefs.putString("day", day);
  prefs.putString("month", month);
  prefs.putString("year", year);
  prefs.putString("where", where.length() > 0 ? where : "Holiday");
  prefs.end();

  if (prefs.begin("geo", false))
  {
    prefs.clear();
    prefs.end();
  }

  hasCachedCoords = false;
  hasHomeCoords = false;
  weatherGeoFailed = false;
  homeGeoFailed = false;

  drawModernHeader("Settings Saved");

  tft.fillRoundRect(12, 44, SCREEN_W - 24, 148, 8, UI_CARD);
  tft.drawRoundRect(12, 44, SCREEN_W - 24, 148, 8, UI_SUCCESS_DK);

  int16_t cx = SCREEN_W / 2;
  int16_t cy = 76;
  tft.fillCircle(cx, cy, 16, UI_SUCCESS_DK);
  tft.drawCircle(cx, cy, 16, UI_SUCCESS);
  tft.drawLine(cx - 7, cy, cx - 2, cy + 5, TFT_WHITE);
  tft.drawLine(cx - 6, cy, cx - 2, cy + 4, TFT_WHITE);
  tft.drawLine(cx - 2, cy + 5, cx + 8, cy - 6, TFT_WHITE);
  tft.drawLine(cx - 2, cy + 4, cx + 8, cy - 7, TFT_WHITE);

  tft.setFreeFont(nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_SUCCESS, UI_CARD);
  tft.drawString("Preferences Saved!", cx, 108, 2);

  String destLabel = where.length() > 0 ? where : "Holiday";
  String summary = destLabel + " - " + day + "/" + month + "/" + year + " " + hour + ":" + mins;
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString(summary, cx, 134, 2);

  tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString("Restarting device...", cx, 214, 2);
  tft.setTextDatum(TL_DATUM);

  delay(2000);
  ESP.restart();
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

void wakeFromScreenSaver(bool isArrived)
{
  inScreenSaver = false;
  releaseCrabSprite();
  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  drawWeatherBadge();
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
  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  drawWeatherBadge();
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

  if (inScreenSaver)
  {
    if (currentBacklightLevel != BL_BRIGHT_NIGHT)
    {
      currentBacklightLevel = BL_BRIGHT_NIGHT;
      ledcWrite(BL_PWM_CHANNEL, currentBacklightLevel);
    }
    return;
  }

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

    if (!inDimClockMode && !isWeatherPopupOpen && !isBirthdayPopupOpen &&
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

  tft.fillScreen(TFT_BLACK);
  displaySSIDAndWhen();
  drawStaticBackgroundImage();
  drawWhere(isArrived);
  if (gWeatherEnabled)
  {
    drawWeatherBadge();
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
#if __has_include(<qrcode.h>)
  #include <qrcode.h>
  #define HAS_QRCODE_LIB 1
#elif __has_include("qrcode.h")
  #include "qrcode.h"
  #define HAS_QRCODE_LIB 1
#else
  #define HAS_QRCODE_LIB 0
#endif
void openWebPortalScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  const int16_t infoX = 10, iconBtnW = 46;
  const int16_t wifiX = 64;
  const int16_t backX = 216, backW = 94;
  const int16_t btnY = 197, btnH = 34;

  auto drawSettingsQrPage = [&]() {
    drawModernHeader("Settings");
    tft.drawFastHLine(10, 191, 300, 0x3186);

    // Info "(i)" icon button -> System Stats
    tft.fillRoundRect(infoX, btnY, iconBtnW, btnH, 7, 0x18E3);
    tft.drawRoundRect(infoX, btnY, iconBtnW, btnH, 7, 0x4B95);
    int16_t icx = infoX + iconBtnW / 2, icy = btnY + btnH / 2;
    tft.drawCircle(icx, icy, 9, 0x5E7F);
    tft.fillCircle(icx, icy - 4, 1, TFT_WHITE);
    tft.fillRect(icx - 1, icy - 1, 3, 6, TFT_WHITE);

    // Wi-Fi icon button -> Wi-Fi Setup
    tft.fillRoundRect(wifiX, btnY, iconBtnW, btnH, 7, 0x18E3);
    tft.drawRoundRect(wifiX, btnY, iconBtnW, btnH, 7, 0x4B95);
    int16_t wcx = wifiX + iconBtnW / 2, wcy = btnY + btnH / 2 + 6;
    tft.fillCircle(wcx, wcy, 2, TFT_WHITE);
    tft.drawArc(wcx, wcy, 6, 5, 135, 225, TFT_SILVER, 0x18E3);
    tft.drawArc(wcx, wcy, 10, 9, 135, 225, TFT_WHITE, 0x18E3);
    tft.drawArc(wcx, wcy, 14, 13, 135, 225, 0x5E7F, 0x18E3);

    // Blue Back button
    drawModernButton(backX, btnY, backW, btnH, "Back", 0x0A4F, 0x3E7F, TFT_WHITE);

    const int16_t cardX = 10, cardY = 32, cardW = 300, cardH = 152;
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, 0x18E3);
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, 0x4B95);

    String ipUrl = "http://" + WiFi.localIP().toString();
    String mdnsUrl = "http://" + String(otaHostname) + ".local";

    const int16_t qrBoxX = cardX + 12, qrBoxY = cardY + 18, qrBoxSize = 116;
    tft.fillRoundRect(qrBoxX, qrBoxY, qrBoxSize, qrBoxSize, 6, TFT_WHITE);

#if HAS_QRCODE_LIB
    QRCode qrcode;
    uint8_t qrcodeData[qrcode_getBufferSize(3)];
    qrcode_initText(&qrcode, qrcodeData, 3, ECC_LOW, ipUrl.c_str());
    int scale = (qrBoxSize - 12) / qrcode.size;
    if (scale < 2)
      scale = 2;
    int totalPx = qrcode.size * scale;
    int ox = qrBoxX + (qrBoxSize - totalPx) / 2;
    int oy = qrBoxY + (qrBoxSize - totalPx) / 2;
    for (uint8_t y = 0; y < qrcode.size; y++)
    {
      for (uint8_t x = 0; x < qrcode.size; x++)
      {
        if (qrcode_getModule(&qrcode, x, y))
        {
          tft.fillRect(ox + x * scale, oy + y * scale, scale, scale, TFT_BLACK);
        }
      }
    }
#else
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_BLACK, TFT_WHITE);
    tft.drawString("Scan QR", qrBoxX + qrBoxSize / 2, qrBoxY + qrBoxSize / 2, 2);
#endif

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
  const int16_t mainW = 98;
  const int16_t mainH = 54;
  const int16_t mainGapX = 6;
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
  const uint16_t TOG_BG      = 0x3186; // Lighter mid-slate grey for clear contrast on tires & dark icons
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

  auto drawRainTile = [&]() {
    int16_t x = mainX(0), y = mainY(0), cy = y + mainH / 2;
    bool on = gWeatherEnabled;
    drawMainFrame(0, 0);

    int16_t dcx = on ? (x + 34) : (x + mainW / 2);
    uint16_t dropCol  = on ? 0x5E7F : TFT_DARKGREY;
    uint16_t innerCol = on ? 0x1A68 : 0x2104;
    uint16_t shineCol = on ? TFT_WHITE : TFT_SILVER;

    tft.fillCircle(dcx, cy + 4, 12, dropCol);
    tft.fillTriangle(dcx - 12, cy + 2, dcx + 12, cy + 2, dcx, cy - 16, dropCol);
    tft.fillCircle(dcx, cy + 4, 8, innerCol);
    tft.fillTriangle(dcx - 8, cy + 2, dcx + 8, cy + 2, dcx, cy - 11, innerCol);
    tft.drawLine(dcx - 6, cy + 1, dcx - 3, cy - 6, shineCol);

    if (on)
    {
      tft.setFreeFont(nullptr);
      tft.setTextFont(2);
      tft.setTextSize(1);
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(TFT_WHITE, TILE_BG);
      tft.drawString(gRainAsPercent ? "%" : "mm", x + 55, cy + 1, 2);
    }
  };

  auto drawF1Tile = [&]() {
    int16_t x = mainX(1), y = mainY(0), cx = x + mainW / 2, cy = y + mainH / 2;
    drawMainFrame(1, 0);

    const uint16_t F1_RED = 0xE8E0;
    tft.fillTriangle(cx - 34, cy + 10, cx - 21, cy - 10, cx - 26, cy + 10, F1_RED);
    tft.fillTriangle(cx - 21, cy - 10, cx - 15, cy - 10, cx - 26, cy + 10, F1_RED);
    tft.fillCircle(cx - 18, cy - 6, 4, F1_RED);
    tft.fillRect(cx - 18, cy - 10, 32, 6, F1_RED);
    tft.fillTriangle(cx + 14, cy - 10, cx + 20, cy - 10, cx + 14, cy - 4, F1_RED);

    tft.fillTriangle(cx - 22, cy + 10, cx - 14, cy - 2, cx - 15, cy + 10, F1_RED);
    tft.fillTriangle(cx - 14, cy - 2, cx - 9, cy - 2, cx - 15, cy + 10, F1_RED);
    tft.fillCircle(cx - 11, cy + 1, 3, F1_RED);
    tft.fillRect(cx - 11, cy - 2, 21, 5, F1_RED);
    tft.fillTriangle(cx + 10, cy - 2, cx + 15, cy - 2, cx + 10, cy + 3, F1_RED);

    tft.fillTriangle(cx + 12, cy + 10, cx + 23, cy - 10, cx + 31, cy - 10, F1_RED);
    tft.fillTriangle(cx + 12, cy + 10, cx + 31, cy - 10, cx + 20, cy + 10, F1_RED);
  };

  auto drawSettingsGearOnly = [&]() {
    int16_t cx = 290, cy = 53;
    for (int a = 0; a < 8; a++)
    {
      float rad = a * 0.785398f;
      int16_t gx = cx + (int16_t)roundf(cosf(rad) * 13.0f);
      int16_t gy = cy + (int16_t)roundf(sinf(rad) * 13.0f);
      tft.fillCircle(gx, gy, 3, TFT_SILVER);
    }
    tft.fillCircle(cx, cy, 11, TFT_SILVER);
    tft.fillCircle(cx, cy, 4, BG_MAIN);
  };
  auto drawIssTile = [&]() {
    int16_t x = mainX(0), y = mainY(1), cx = x + mainW / 2, cy = y + mainH / 2;
    drawMainFrame(0, 1);

    tft.drawFastHLine(cx - 34, cy, 68, TFT_SILVER);
    tft.drawFastHLine(cx - 34, cy - 1, 68, TFT_LIGHTGREY);

    auto drawSolarWing = [&](int16_t wx, int16_t wy) {
      tft.fillRect(wx, wy, 17, 10, 0x1B9F);
      tft.drawRect(wx, wy, 17, 10, 0x7E7F);
      tft.drawFastVLine(wx + 5, wy, 10, 0x7E7F);
      tft.drawFastVLine(wx + 11, wy, 10, 0x7E7F);
      tft.drawFastHLine(wx, wy + 5, 17, 0x5E7F);
    };

    drawSolarWing(cx - 33, cy - 14);
    drawSolarWing(cx - 33, cy + 4);
    drawSolarWing(cx + 16, cy - 14);
    drawSolarWing(cx + 16, cy + 4);

    tft.fillRoundRect(cx - 11, cy - 5, 22, 10, 3, TFT_WHITE);
    tft.fillRect(cx - 4, cy - 6, 8, 12, TFT_GOLD);
    tft.fillRect(cx - 3, cy - 11, 6, 5, TFT_SILVER);
    tft.fillRect(cx - 3, cy + 6, 6, 5, TFT_SILVER);
    tft.drawFastHLine(cx - 6, cy - 9, 12, TFT_WHITE);
    tft.drawFastHLine(cx - 6, cy + 9, 12, TFT_WHITE);
  };

  auto drawPlanetsTile = [&]() {
    int16_t x = mainX(1), y = mainY(1), cx = x + mainW / 2, cy = y + mainH / 2;
    drawMainFrame(1, 1);

    tft.drawEllipse(cx, cy, 30, 8, 0xCE59);
    tft.drawEllipse(cx, cy, 26, 7, 0x9CD3);
    tft.fillCircle(cx, cy, 12, 0xE580);
    tft.fillCircle(cx - 3, cy - 3, 9, 0xFEA0);
    tft.fillCircle(cx - 5, cy - 5, 4, 0xFFE8);
    tft.drawFastHLine(cx - 9, cy - 1, 18, 0xD4A0);
    tft.drawFastHLine(cx - 8, cy + 3, 16, 0xC420);
    for (int dx = -29; dx <= 29; dx++)
    {
      float nx = dx / 29.0f;
      int16_t ry = (int16_t)roundf(sqrtf(fmaxf(0.0f, 1.0f - nx * nx)) * 7.5f);
      tft.drawPixel(cx + dx, cy + ry, TFT_WHITE);
      tft.drawPixel(cx + dx, cy + ry + 1, TFT_GOLD);
    }
    tft.fillCircle(cx + 24, cy - 11, 3, 0x7E7F);
    tft.fillCircle(cx + 23, cy - 12, 1, TFT_WHITE);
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
      // Render ultra-detailed 2026 F1 car (64x34) into 16-bit sprite over mid-grey TOG_BG
      TFT_eSprite carSpr(&tft);
      carSpr.setColorDepth(16);
      if (carSpr.createSprite(64, 34) != nullptr)
      {
        carSpr.fillSprite(TOG_BG);

        // Random 2026 Livery: 0 = Ferrari, 1 = McLaren, 2 = Mercedes
        int livery = esp_random() % 3;
        uint16_t primaryCol  = (livery == 0) ? 0xE8E0 : ((livery == 1) ? 0xFC60 : 0xCE59); // Rosso / Papaya / Silver
        uint16_t shadeCol    = (livery == 0) ? 0x9800 : ((livery == 1) ? 0xB340 : 0x7BEF); // Bodywork shadow
        uint16_t accentCol   = (livery == 0) ? TFT_WHITE : ((livery == 1) ? 0x18E3 : 0x07F9); // White / Carbon / Petronas Teal
        uint16_t stripeCol   = (livery == 0) ? TFT_GOLD : ((livery == 1) ? 0x3E7F : 0x07F9); // Yellow / Blue / Teal
        uint16_t helmetCol   = (livery == 0) ? TFT_GOLD : ((livery == 1) ? 0xFFE0 : 0x07F9);
        uint16_t tireRingCol = (livery == 0) ? 0xF800 : ((livery == 1) ? TFT_GOLD : TFT_WHITE); // Pirelli Soft/Med/Hard

        // 1. Track ground shadow
        carSpr.drawFastHLine(3, 30, 58, 0x2104);
        carSpr.drawFastHLine(6, 31, 52, 0x2945);

        // 2. Carbon Venturi floor, bargeboard & rear diffuser
        carSpr.fillRect(11, 22, 36, 3, 0x1082);
        carSpr.drawFastHLine(12, 24, 34, 0x6B4D); // Floor edge highlight
        carSpr.fillTriangle(8, 22, 12, 19, 12, 24, 0x1082); // Rear diffuser ramp

        // 3. 2026 Dual-Element Rear Wing + Endplate + Shark Fin
        carSpr.fillRect(3, 6, 4, 15, 0x1082);               // Rear wing endplate
        carSpr.drawFastVLine(3, 6, 15, accentCol);           // Endplate leading edge
        carSpr.fillRect(2, 5, 8, 3, primaryCol);             // Upper flap
        carSpr.fillRect(4, 9, 6, 2, accentCol);              // Lower beam wing
        carSpr.fillTriangle(9, 11, 21, 7, 21, 14, primaryCol); // Dorsal shark fin
        carSpr.drawLine(9, 11, 21, 7, accentCol);

        // 4. Sculpted Engine Cover + Overhead Airbox & T-Cam
        carSpr.fillTriangle(11, 14, 24, 8, 24, 21, primaryCol);
        carSpr.fillRect(21, 8, 6, 13, primaryCol);
        carSpr.fillRect(23, 5, 3, 3, 0x1082);                // T-cam stalk
        carSpr.drawFastHLine(21, 5, 6, (livery == 1) ? TFT_GOLD : TFT_WHITE); // T-cam bar
        carSpr.fillTriangle(23, 9, 26, 9, 26, 12, 0x1082);   // Airbox intake

        // 5. Deep-Undercut 2026 Sidepod + Livery Swoosh + Cooling Louvers
        carSpr.fillRoundRect(16, 14, 23, 8, 3, primaryCol);
        carSpr.fillRect(17, 20, 20, 2, shadeCol);            // Sidepod undercut shadow
        carSpr.drawLine(18, 17, 37, 14, accentCol);          // Primary livery slash
        carSpr.drawLine(19, 18, 37, 15, stripeCol);          // Secondary pin-stripe
        // Cooling gill slots on top of sidepod
        for (int g = 0; g < 4; g++)
          carSpr.drawPixel(22 + g * 3, 14, 0x1082);

        // 6. Cockpit, Driver Helmet & Titanium Halo
        carSpr.fillRect(27, 11, 8, 4, 0x1082);               // Cockpit opening
        carSpr.fillCircle(29, 11, 3, helmetCol);             // Driver helmet
        carSpr.drawFastHLine(29, 10, 3, 0x18E3);             // Dark visor
        carSpr.drawLine(26, 11, 33, 9, 0x4228);              // Halo upper rail
        carSpr.drawLine(33, 9, 37, 13, 0x4228);              // Halo front pillar

        // 7. Tapered 2026 Low Nosecone + 3-Element Active Front Wing
        carSpr.fillTriangle(37, 13, 58, 20, 37, 21, primaryCol);
        carSpr.fillTriangle(37, 19, 58, 20, 37, 21, shadeCol);
        carSpr.drawLine(38, 14, 56, 19, accentCol);          // Nose stripe
        carSpr.fillRect(51, 21, 11, 3, 0x1082);              // Front wing mainplane
        carSpr.fillRect(53, 19, 8, 2, primaryCol);           // Upper active flap
        carSpr.fillRoundRect(58, 17, 4, 7, 1, accentCol);    // Sculpted front endplate

        // 8. 18-Inch Pirelli Wheels (High-Contrast Sidewalls + Spoked Rims)
        auto drawDetailedWheel = [&](int16_t wx, int16_t wy, int16_t r) {
          carSpr.fillCircle(wx, wy, r, TFT_BLACK);           // Rubber tread
          carSpr.drawCircle(wx, wy, r, 0xB596);              // Crisp outer sidewall highlight
          carSpr.drawCircle(wx, wy, r - 2, tireRingCol);     // Pirelli compound stripe
          carSpr.fillCircle(wx, wy, r - 3, 0x2945);          // Rim barrel
          carSpr.drawFastHLine(wx - 2, wy, 5, accentCol);    // Wheel spokes
          carSpr.drawFastVLine(wx, wy - 2, 5, accentCol);
          carSpr.fillCircle(wx, wy, 1, TFT_GOLD);            // Center wheel nut
        };
        drawDetailedWheel(14, 23, 7); // Rear wheel
        drawDetailedWheel(48, 23, 7); // Front wheel

        carSpr.pushSprite(cx - 32, cy - 17);
        carSpr.deleteSprite();
      }
    }
    else
    {
      // Detailed Maldives tropical island (Holiday Mode)
      tft.fillCircle(cx + 12, cy - 9, 5, 0xFEA0);
      tft.fillCircle(cx + 12, cy - 9, 3, 0xFFE8);

      tft.fillRect(cx - 22, cy + 10, 44, 3, 0x259A);
      tft.fillEllipse(cx - 2, cy + 11, 18, 3, 0xFEA0);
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
    if (verStr.length() > 11)
      verStr = verStr.substring(0, 11);
    tft.drawString(verStr, 310, 14, 2);
    tft.drawFastHLine(0, 28, 320, 0x2965);

    drawRainTile();
    drawF1Tile();
    drawSettingsGearOnly();
    drawIssTile();
    drawPlanetsTile();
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
        for (int c = 0; c < 3; c++)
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
        prefs.begin("hol", false);
        prefs.putBool("wxen", gWeatherEnabled);
        prefs.putBool("rainpct", gRainAsPercent);
        prefs.end();
        playBeep(980, 45);
        drawRainTile();
      }
      else if (hitRow == 0 && hitCol == 1) // F1 Hub
      {
        playBeep(1047, 50);
        openF1HubScreen();
        redrawAllSetup();
      }
      else if (tx >= 260 && ty >= 30 && ty <= 82) // Top-right Settings Gear
      {
        playBeep(880, 50);
        openWebPortalScreen();
        redrawAllSetup();
      }
      else if (hitRow == 1 && hitCol == 0) // ISS
      {
        playBeep(1047, 50);
        openIssTrackerScreen();
        redrawAllSetup();
      }
      else if (hitRow == 1 && hitCol == 1) // Planets
      {
        playBeep(1047, 50);
        openPlanetsTrackerScreen();
        redrawAllSetup();
      }
      else if (ty >= botY && ty <= (botY + togH))
      {
        if (tx >= togX(0) && tx <= togX(0) + togW) // Audio toggle
        {
          gSoundEnabled = !gSoundEnabled;
          LcarsAudio::setEnabled(gSoundEnabled);
          prefs.begin("hol", false);
          prefs.putBool("sound", gSoundEnabled);
          prefs.end();
          if (gSoundEnabled) playBeep(1047, 50);
          drawAudioToggle();
        }
        else if (tx >= togX(1) && tx <= togX(1) + togW) // Dim toggle
        {
          gDimmerEnabled = !gDimmerEnabled;
          prefs.begin("hol", false);
          prefs.putBool("dim", gDimmerEnabled);
          prefs.end();
          playBeep(980, 45);
          drawDimToggle();
        }
        else if (tx >= togX(2) && tx <= togX(2) + togW) // Mode toggle (Holiday / F1)
        {
          gF1ModeEnabled = !gF1ModeEnabled;
          prefs.begin("hol", false);
          prefs.putBool("f1mode", gF1ModeEnabled);
          prefs.end();
          playBeep(1047, 50);
          drawModeToggle();
        }
        else if (tx >= startBtnX && tx <= (startBtnX + startBtnW)) // Play (Start)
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
  if (inScreenSaver)
  {
    // Restore the twilight strip below the night-sky LED clock (y = 70..95)
    tft.fillRect(0, 70, SCREEN_W, 12, 0x0085);
    tft.fillRect(0, 82, SCREEN_W, 8, 0x0108);
    tft.fillRect(0, 90, SCREEN_W, 6, 0x018B);
  }
  else if (inDimClockMode)
  {
    tft.fillRect(0, 148, SCREEN_W, 24, TFT_BLACK);
  }
  else
  {
    // Reuse pre-allocated 320x48 countdownFgSprite to restore y = 218..239 with zero heap allocation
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
  // Ensure the weather forecast pill isn't left on screen at the same time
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

  int16_t stripY = inScreenSaver ? 70 : (inDimClockMode ? 148 : 218);
  int16_t stripH = inScreenSaver ? 26 : (inDimClockMode ? 24 : (SCREEN_H - stripY));
  int16_t pillY  = inScreenSaver ? 4  : (inDimClockMode ? 3  : 2);
  int16_t pillH  = 20;

  // 1. Prepare 16-bit background strip matching the active screen mode
  TFT_eSprite bgSpr(&tft);
  bgSpr.setColorDepth(16);
  if (bgSpr.createSprite(SCREEN_W, stripH) == nullptr)
    return;

  if (inScreenSaver)
  {
    bgSpr.fillRect(0, 0, SCREEN_W, 12, 0x0085);
    bgSpr.fillRect(0, 12, SCREEN_W, 8, 0x0108);
    bgSpr.fillRect(0, 20, SCREEN_W, 6, 0x018B);
  }
  else if (inDimClockMode)
  {
    bgSpr.fillSprite(TFT_BLACK);
  }
  else
  {
    fillSpriteWithMaldivesSlice(bgSpr, stripY, stripH);
  }

  // 2. Draw pill shape, border, dot & text onto an 8-bit foreground mask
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

  // 3. Alpha-blend with lighter translucency (95) over background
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

void drawCountdownLeft(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawLocal)
{
  const int16_t boxY = 166;
  const int16_t boxH = 50;

  TFT_eSprite bgSpr(&tft);
  bgSpr.setColorDepth(16);
  if (bgSpr.createSprite(SCREEN_W, boxH) == nullptr)
    return;

  if (inDimClockMode)
  {
    bgSpr.fillSprite(TFT_BLACK);
  }
  else
  {
    fillSpriteWithMaldivesSlice(bgSpr, boxY, boxH);
  }

  TFT_eSprite fgSpr(&tft);
  fgSpr.setColorDepth(8);
  if (fgSpr.createSprite(SCREEN_W, boxH) == nullptr)
  {
    bgSpr.deleteSprite();
    return;
  }
  fgSpr.fillSprite(TFT_BLACK);
  fgSpr.setFreeFont(nullptr);

  int activeMode = countdownClockMode;
  if (isArrived && activeMode == 0)
  {
    activeMode = 1;
  }

  char mainStr[20];
  char subStr[36] = "";
  uint16_t mainCol = inDimClockMode ? TFT_WHITE : (gF1ModeEnabled ? TFT_GOLD : TFT_NAVY);

  if (activeMode == 0)
  {
    char sep = showColon ? ':' : ' ';
    if (days > 0)
    {
      snprintf(mainStr, sizeof(mainStr), "%d.%02d%c%02d%c%02d", days, hours, sep, mins, sep, secs);
      snprintf(subStr, sizeof(subStr), "DAYS       HRS       MINS       SECS");
    }
    else
    {
      snprintf(mainStr, sizeof(mainStr), "%02d%c%02d%c%02d", hours, sep, mins, sep, secs);
      snprintf(subStr, sizeof(subStr), "HRS         MINS         SECS");
    }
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
    char sep = showColon ? ':' : ' ';
    snprintf(mainStr, sizeof(mainStr), "%02d%c%02d%c%02d", dispTm.tm_hour, sep, dispTm.tm_min, sep, dispTm.tm_sec);
  }

  fgSpr.setTextDatum(TC_DATUM);
  fgSpr.setTextColor(TFT_NAVY, TFT_BLACK);
  fgSpr.drawString(mainStr, (SCREEN_W / 2) + 1, 1, 7);

  fgSpr.setTextColor(TFT_WHITE, TFT_BLACK);
  fgSpr.drawString(mainStr, SCREEN_W / 2, 0, 7);

  if (!inDimClockMode && subStr[0] != '\0')
  {
    fgSpr.setTextFont(2);
    fgSpr.setTextSize(1);
    fgSpr.setTextColor(TFT_NAVY, TFT_BLACK);
    fgSpr.drawString(subStr, (SCREEN_W / 2) + 1, 35, 2);
    fgSpr.setTextColor(TFT_WHITE, TFT_BLACK);
    fgSpr.drawString(subStr, SCREEN_W / 2, 34, 2);
  }

  fgSpr.setTextDatum(TL_DATUM);

  for (int16_t y = 0; y < boxH; y++)
  {
    for (int16_t x = 0; x < SCREEN_W; x++)
    {
      uint16_t fgPix = fgSpr.readPixel(x, y);
      if (fgPix != TFT_BLACK)
      {
        uint16_t bgPix = bgSpr.readPixel(x, y);
        if (fgPix == TFT_WHITE)
        {
          bgSpr.drawPixel(x, y, tft.alphaBlend(235, mainCol, bgPix));
        }
        else
        {
          bgSpr.drawPixel(x, y, tft.alphaBlend(140, TFT_WHITE, bgPix));
        }
      }
    }
  }

  fgSpr.deleteSprite();
  bgSpr.pushSprite(0, boxY);
  bgSpr.deleteSprite();
}



// ============================================================================
// Setup & Loop
// ============================================================================
void setup()
{
  // 1. Wake display & turn on backlight FIRST for instant visual feedback
  tft.init();
  initBacklightPWM();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);

  // Eliminate ILI9341 dark-slate panel shimmer (lock 70Hz refresh + tune VCOM)
  tft.startWrite();
  tft.writecommand(0xB1); // Frame Rate Control (Normal Mode)
  tft.writedata(0x00);
  tft.writedata(0x1B);    // 70 Hz (eliminates 60Hz beat shimmer)
  tft.writecommand(0xC5); // VCOM Control 1
  tft.writedata(0x31);
  tft.writedata(0x3C);
  tft.writecommand(0xC7); // VCOM Control 2
  tft.writedata(0xC0);
  tft.endWrite();

  initHostname();
  initCpuTelemetry();
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                  // Stop periodic modem-sleep radio wake spikes
  WiFi.setAutoReconnect(true);           // Auto-recover if hotel AP drops overnight
  WiFi.setTxPower(WIFI_POWER_19_5dBm);   // Full TX power for weak hotel room Wi-Fi
  WiFiMulti wifiMulti;
  String savedLabel = "";
  int savedWifiCount = loadSavedWifiSlots(wifiMulti, savedLabel);
  drawBootWelcomeScreen(savedLabel);

  // 2. Initialize audio pin silently (no startup chime)
  LcarsAudio::begin(AZTOUCH_BEEPER);

  Serial.begin(115200);
  touch.begin();
  touch.setRotation(1);

  // 3. Load & validate saved holiday preferences (falls back to defaults if unset)
  readPreferences();
  LcarsAudio::setEnabled(gSoundEnabled);

  WiFiManager wifiManager;
  wifiManager.setDebugOutput(false);
  std::vector<const char *> wmMenu = {"wifi", "exit"};
  wifiManager.setMenu(wmMenu);
  wifiManager.setAPCallback(configModeCallback);
  wifiManager.setBreakAfterConfig(true);   // Exit portal immediately after Save is clicked
  wifiManager.setConfigPortalTimeout(600); // 10 minutes (600 seconds)
  wifiManager.setConfigPortalBlocking(false);

  // 4. Scan & connect to any of the up to 5 saved Wi-Fi networks (15s timeout)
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

  // Fall back to WiFiManager AP hotspot if no saved Wi-Fi or none in range
  if (!wifiConnected)
  {
    Serial.println("Saved Wi-Fi not in range; starting setup hotspot...");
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

  // 5. Start OTA; only show the Settings screen if user holds the screen at boot
  gMdnsOk = setupOTA();
  bool mdnsOk = gMdnsOk;

  uint16_t bootTx, bootTy;
  bool userHeldScreen = getTouchPixel(bootTx, bootTy);

  checkAndPromptFirmwareUpdate();
  if (userHeldScreen)
  {
    playBeep(880, 60);

    while (areWeConfiguring(mdnsOk))
    {
      otaServer.stop();
      WiFi.disconnect(false);
      delay(100);

      String apName = String(otaHostname);
      drawSetupPortalScreen(apName, false);

      wifiManager.setConfigPortalBlocking(false);
      wifiManager.startConfigPortal(apName.c_str());

      bool portalCancelled = false;
      runNonBlockingPortal(wifiManager, 600000UL, &portalCancelled);

      wifiManager.setConfigPortalBlocking(true);

      if (!portalCancelled && WiFi.status() == WL_CONNECTED)
      {
        saveWifiSlot(WiFi.SSID(), WiFi.psk());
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

      if (portalCancelled)
      {
        continue;
      }
      break;
    }

    drawModernHeader("Startup");
    updateBootStepRow(0, BOOT_STEP_DONE, "Connected to Wi-Fi", WiFi.SSID());
  }
  else
  {
    Serial.println("No touch held at boot; skipping boot config screen.");
  }

  // 6. Sync NTP time on the boot screen, falling back to HTTPS Date header if NTP is blocked
  configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "://google.com");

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
      configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "://google.com");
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
    drawF1MainStatic();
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
    startBackgroundF1Fetch(false);
  }

  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();

  Serial.println("setup() complete");
}
void loop()
{
  static time_t lastRenderedSec = 0;
  static bool blinkState = false;
  static unsigned long lastWifiCheckMs = 0;
  static unsigned long lastF1FetchMs = 0;
  static bool lastF1ModeState = false;

  unsigned long loopStartMs = millis();
  gLoopCount++;
  updateTelemetry();

  otaServer.handleClient();
  if (otaInProgress)
    return;

  LcarsAudio::update();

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
    F1SessionInfo nextSess = {};
    String gpTitle, locName;
    int rnd = 0, ssn = 2026;
    if (getNextF1Session(nextSess, gpTitle, locName, rnd, ssn) && nextSess.epochUtc > 0)
    {
      diffSecs = difftime(nextSess.epochUtc, nowUtc);
      if (diffSecs < 0)
        diffSecs = 0;
    }
    else
    {
      diffSecs = 0;
    }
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
    if (!gF1ModeEnabled && !isWeatherPopupOpen && !isBirthdayPopupOpen)
    {
      hideClockModePill();
    }
    else
    {
      isClockModePillVisible = false;
    }
  }

  if (isForecastPillVisible && (millis() - forecastPillShownMs >= 2500UL))
  {
    if (!gF1ModeEnabled && !inScreenSaver && !inDimClockMode && !isWeatherPopupOpen && !isBirthdayPopupOpen)
    {
      hideForecastPill();
    }
    else
    {
      isForecastPillVisible = false;
    }
  }

  if (triggerTestBirthday)
  {
    triggerTestBirthday = false;
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    lastInteractionMillis = millis();
    lastBacklightBoostMs = millis();
    if (inScreenSaver)
      wakeFromScreenSaver(isArrived);
    if (inDimClockMode)
      wakeFromDimClockMode(isArrived);
    updateAutoBacklight(isArrived);
    triggerBirthdayCelebration(true);
    lastRenderedSec = 0;
  }

  if (triggerTestScreensaver)
  {
    triggerTestScreensaver = false;
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    isWeatherPopupOpen = false;
    isBirthdayPopupOpen = false;
    inDimClockMode = false;
    inScreenSaver = true;
    updateScreenSaverEyes(true);
    lastRenderedSec = 0;
    yield();
    return;
  }

  if (triggerOpenIssFromWeb)
  {
    triggerOpenIssFromWeb = false;
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    isWeatherPopupOpen = false;
    isBirthdayPopupOpen = false;
    if (inScreenSaver)
      wakeFromScreenSaver(isArrived);
    if (inDimClockMode)
      wakeFromDimClockMode(isArrived);
    updateAutoBacklight(isArrived);
    openIssTrackerScreen();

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
  }

  if (triggerOpenPlanetsFromWeb)
  {
    triggerOpenPlanetsFromWeb = false;
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    isWeatherPopupOpen = false;
    isBirthdayPopupOpen = false;
    if (inScreenSaver)
      wakeFromScreenSaver(isArrived);
    if (inDimClockMode)
      wakeFromDimClockMode(isArrived);
    updateAutoBacklight(isArrived);
    openPlanetsTrackerScreen();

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
  }

  if (pendingCloudOtaUrl.length() > 0)
  {
    String url = pendingCloudOtaUrl;
    pendingCloudOtaUrl = "";
    triggerCloudOTAFromWeb(url);
  }

  if (!gF1ModeEnabled && gBirthdayEnabled && isBirthdayToday(rawlocal))
  {
    struct tm localTm = getActiveLocalTm(rawlocal);
    int curYear = localTm.tm_year + 1900;
    bool pastMorningWake = (localTm.tm_hour > 8) || (localTm.tm_hour == 8 && localTm.tm_min >= 30);

    if (pastMorningWake && gLastCelebratedBdayYear != curYear)
    {
      gLastCelebratedBdayYear = curYear;
      prefs.begin("hol", false);
      prefs.end();

      isClockModePillVisible = false;
      isForecastPillVisible = false;
      lastInteractionMillis = millis();
      lastBacklightBoostMs = millis();
      if (inScreenSaver)
        wakeFromScreenSaver(isArrived);
      if (inDimClockMode)
        wakeFromDimClockMode(isArrived);
      updateAutoBacklight(isArrived);
      triggerBirthdayCelebration(true);
      lastRenderedSec = 0;
    }
  }

  updateAutoBacklight(isArrived);
  // Background F1 schedule refresh when F1 Mode is enabled
  if (gF1ModeEnabled)
  {
    if (!lastF1ModeState)
    {
      drawF1MainStatic();
      lastRenderedSec = 0;
    }
    if (!lastF1ModeState || (!f1FetchInProgress && (lastF1FetchMs == 0 || (millis() - lastF1FetchMs >= WEATHER_INTERVAL_MS))))
    {
      lastF1FetchMs = millis();
      startBackgroundF1Fetch(false);
    }
    if (f1ReadyToDraw)
    {
      f1ReadyToDraw = false;
      if (!inScreenSaver && !inDimClockMode)
      {
        drawF1MainStatic();
        lastRenderedSec = 0;
      }
    }
  }
  else if (lastF1ModeState)
  {
    if (!inScreenSaver && !inDimClockMode)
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
    if (!gF1ModeEnabled && !inScreenSaver && !inDimClockMode && !isWeatherPopupOpen && !isBirthdayPopupOpen)
    {
      drawWeatherBadge();
    }
  }

  if (inScreenSaver)
  {
    if (freshTap)
    {
      if (ty <= 78)
      {
        cycleCountdownClockMode(isArrived);
        lastRenderedSec = 0;
      }
      else if (handleScreenSaverTap())
      {
        isClockModePillVisible = false;
        isForecastPillVisible = false;
        playBeep(1047, 50);
        wakeFromScreenSaver(isArrived);
        if (gF1ModeEnabled)
          drawF1MainStatic();
        lastRenderedSec = 0;
      }
      else
      {
        playBeep(520, 45);
        delay(50);
        playBeep(330, 70);
        updateScreenSaverEyes(false);
        yield();
        return;
      }
    }
    else
    {
      updateScreenSaverEyes(false);
    }
  }

  if (inDimClockMode && freshTap)
  {
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    wakeFromDimClockMode(isArrived);
    if (gF1ModeEnabled)
      drawF1MainStatic();
    lastRenderedSec = 0;
    freshTap = false;
  }

  if (isBirthdayPopupOpen)
  {
    if (freshTap || (millis() - birthdayPopupOpenedMs >= 20000UL))
    {
      closeBirthdayCelebration(isArrived);
      lastRenderedSec = 0;
      freshTap = false;
    }
  }

  if (isWeatherPopupOpen && (millis() - weatherPopupOpenedMs >= 15000UL))
  {
    closeWeatherDetailPopup(isArrived);
    lastRenderedSec = 0;
  }

  if (freshTap && !inScreenSaver && !inDimClockMode && !isWeatherPopupOpen && !isBirthdayPopupOpen && ty <= 40)
  {
    if (!gF1ModeEnabled && tx <= 36)
    {
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      openWifiSetupDirect(isArrived);
      lastRenderedSec = 0;
      return;
    }
    else if (gF1ModeEnabled && tx >= 210 && tx <= 255)
    {
      openWifiSetupDirect(isArrived);
      drawF1MainStatic();
      lastRenderedSec = 0;
      return;
    }
    else if (tx >= 256)
    {
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      playBeep(880, 60);
      openInAppSetup();
      if (gF1ModeEnabled)
        drawF1MainStatic();
      lastRenderedSec = 0;
      return;
    }
    else if (!gF1ModeEnabled && isBirthdayToday(rawlocal))
    {
      isClockModePillVisible = false;
      isForecastPillVisible = false;
      triggerBirthdayCelebration(true);
      lastRenderedSec = 0;
      freshTap = false;
    }
  }

  if (gScreensaverEnabled && !inScreenSaver && (millis() - lastInteractionMillis >= SCREENSAVER_TIMEOUT_MS))
  {
    isClockModePillVisible = false;
    isForecastPillVisible = false;
    isWeatherPopupOpen = false;
    isBirthdayPopupOpen = false;
    inDimClockMode = false;
    inScreenSaver = true;
    updateScreenSaverEyes(true);
    lastRenderedSec = 0;
    yield();
    return;
  }

  if (freshTap && !inScreenSaver && !inDimClockMode && !isBirthdayPopupOpen)
  {
    if (gF1ModeEnabled && ty >= 172 && ty <= 236)
    {
      // Tapping bottom 5-session strip opens full Formula 1 Hub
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
    else if (gF1ModeEnabled && ty >= 46 && ty <= 116)
    {
      // Tapping ghosted 7-segment LED digits cycles Countdown / Local / UK Time
      countdownClockMode = (countdownClockMode + 1) % 3;
      const int beeps[] = {784, 1047, 1319};
      playBeep(beeps[countdownClockMode], 45);
      lastRenderedSec = 0;
      freshTap = false;
    }
    else if (!gF1ModeEnabled && handleWeatherForecastTouch(tx, ty))
    {
      if (isWeatherPopupOpen)
      {
        isClockModePillVisible = false;
      }
      else
      {
        hideClockModePill();
      }
      playBeep(880, 45);
      lastRenderedSec = 0;
      freshTap = false;
    }
  }

  if (!gF1ModeEnabled && freshTap && !inScreenSaver && !inDimClockMode && !isWeatherPopupOpen && !isBirthdayPopupOpen &&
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
        isBirthdayPopupOpen = false;
        if (inDimClockMode)
          wakeFromDimClockMode(true);
        else if (inScreenSaver)
          wakeFromScreenSaver(true);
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

    if (gF1ModeEnabled && !inScreenSaver && !inDimClockMode)
    {
      drawF1MainCountdown(diffDays, diffHours, diffMins, remSecs, blinkState, rawlocal);
    }
    else if (!isWeatherPopupOpen && !isBirthdayPopupOpen)
    {
      if (inScreenSaver)
      {
        drawScreenSaverClock(diffDays, diffHours, diffMins, remSecs, blinkState, isArrived, rawlocal, getScreenSaverDriftOffset());
      }
      else
      {
        drawCountdownLeft(diffDays, diffHours, diffMins, remSecs, blinkState, isArrived, rawlocal);
      }
    }

    if (!gF1ModeEnabled && !inDimClockMode && !inScreenSaver)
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
