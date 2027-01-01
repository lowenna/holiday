extern volatile bool gAbortActiveSubScreen;
#include "display_config.h"
#include <WiFiManager.h>
#include <WiFiMulti.h>
#include <Preferences.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <time.h>
#include <SPI.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#ifndef BOARD_WAVESHARE_43C
#include <TJpg_Decoder.h>
#endif
#ifndef BOARD_WAVESHARE_43C
#include <XPT2046_Touchscreen.h>
#endif
#include <vector>
#include "audio.h"
#include "iss.h"
#include "planets.h"
#include "fw_version.h"
#include "ota_updater.h"
#include "f1.h"
#include "gpiopins.h"
#include "ui_widgets.h"
#include "nvs_config.h"
#include "touch_backlight.h"
#include "web_portal.h"
#include "holiday_ui.h"
#include "boot_wifi.h"

SET_LOOP_TASK_STACK_SIZE(16384);

constexpr int16_t TOUCH_MIN_Z = 250;
extern bool gHasValidFlashBg;
volatile bool gSettingsUpdatedRedraw = false;

WebServer otaServer(80);

extern void drawWeatherBadge();
extern void drawHourlyForecastBar();
extern void startBackgroundWeatherFetch();
extern volatile bool weatherFetchInProgress;
extern volatile bool weatherReadyToDraw;
extern bool handleWeatherForecastTouch(uint16_t tx, uint16_t ty);
extern void closeWeatherDetailPopup(bool isArrived);
extern bool isWeatherPopupOpen;
extern bool isForecastPillVisible;
extern unsigned long forecastPillShownMs;
extern void hideForecastPill();
extern unsigned long weatherPopupOpenedMs;
extern String weatherTempStr;
extern bool weatherGeoFailed;
extern long destUtcOffsetSec;
extern bool hasDestUtcOffset;
extern unsigned long WEATHER_INTERVAL_MS;
extern unsigned long lastWeatherFetchMs;

extern int gSelectedF1Round;
extern time_t getSelectedF1TargetEpoch(time_t nowUtc);
extern bool stepSelectedF1Round(int delta);
extern bool hasF1CalendarLoaded();

constexpr int16_t SCREEN_W = DISP_W;
constexpr int16_t COUNTDOWN_Y = (DISP_W >= 600) ? 310 : 169;
constexpr int16_t COUNTDOWN_H = (DISP_W >= 600) ? 104 : 48;
const char *MY_TZ = "GMT0BST,M3.5.0/1,M10.5.0";

TFT_eSPI tft;
TFT_eSprite topTimeSprite(&tft);
TFT_eSprite countdownFgSprite(&tft);
Preferences prefs;

bool holidayCelebrated = false;
bool touchWasDown = false;
unsigned long lastInteractionMillis = 0;

char gHour[3] = "10";
char gMins[3] = "00";
char gDay[3] = "05";
char gMonth[3] = "12";
char gYear[5] = "2026";
char gWhere[21] = "Horubadhoo";
char gHomeWhere[21] = "Croydon";
char gClockHex[8] = "#06143a";
uint16_t gClockColor565 = TFT_WHITE;
bool gClockColorIsBright = true;

bool gSoundEnabled = true;
bool gWeatherEnabled = true;
bool gDimmerEnabled = true;
bool gIslandPlusOne = false;
bool gRainAsPercent = false;
bool gUsedHttpTimeFallback = false;
time_t rawhol = 0;

// Plays a short UI feedback tone when audio is enabled
void playBeep(uint16_t freq, uint16_t durMs)
{
#ifndef BOARD_WAVESHARE_43C
  if (gSoundEnabled) tone(AZTOUCH_BEEPER, freq, durMs);
#else
  (void)freq; (void)durMs;
#endif
}

// Returns effective destination timezone offset including optional +1h resort shift
long getEffectiveDestOffsetSec()
{
  return destUtcOffsetSec + (gIslandPlusOne ? 3600L : 0L);
}


// Plays the celebratory ascending chime sequence when holiday arrival time is reached
void playHolidayFanfare()
{
  if (!gSoundEnabled) return;
  LcarsAudio::beepBoot();
  unsigned long start = millis();
  while (millis() - start < 450) LcarsAudio::update();

  const int notes[] = {523, 659, 784, 1047};
  const int durations[] = {140, 140, 140, 420};
#ifndef BOARD_WAVESHARE_43C
  for (int i = 0; i < 4; i++)
  {
    tone(AZTOUCH_BEEPER, notes[i], durations[i]);
    delay(durations[i] + 40);
  }
  noTone(AZTOUCH_BEEPER);
#else
  (void)notes; (void)durations;
#endif
}

// Converts a broken-down UTC struct tm into Unix epoch seconds
time_t utcTmToEpoch(const struct tm &t)
{
  int year = t.tm_year + 1900, month = t.tm_mon + 1, day = t.tm_mday;
  if (month <= 2) { year -= 1; month += 12; }
  long days = 365L * year + year / 4 - year / 100 + year / 400 + (153 * (month - 3) + 2) / 5 + day - 719469L;
  return (time_t)(days * 86400L + t.tm_hour * 3600L + t.tm_min * 60L + t.tm_sec);
}



// Configures ILI9341 display registers to eliminate dark-slate panel shimmer
#ifdef BOARD_WAVESHARE_43C
#include <Wire.h>
#include <esp_system.h>
static void ws43cPulseLcdReset(bool keepBacklightOn) {
  Wire.begin(8, 9, 100000);
  // Set CH422G to output mode (register 0x24 = 0x01)
  Wire.beginTransmission(0x24);
  Wire.write((uint8_t)0x01);
  Wire.endTransmission();

  // EXIO1 = TP_RST, EXIO2 = DISP/BL, EXIO3 = LCD_RST, EXIO4 = SD_CS
  uint8_t baseMask = (1 << 1) | (1 << 4) | (keepBacklightOn ? (1 << 2) : 0);

  // Pull LCD_RST (EXIO3) LOW to exit ST7262 self-test BIST mode
  Wire.beginTransmission(0x38);
  Wire.write((uint8_t)(baseMask & ~(1 << 3)));
  Wire.endTransmission();
  delay(40);

  // Release LCD_RST (EXIO3) HIGH and wait for ST7262 charge-pump stabilization
  Wire.beginTransmission(0x38);
  Wire.write((uint8_t)(baseMask | (1 << 3)));
  Wire.endTransmission();
  delay(120);
}
#endif
static void initDisplayHardware()
{
  tft.init();
#ifdef BOARD_WAVESHARE_43C
  ws43cSetBacklight(true);
#endif
  initBacklightPWM();
#ifdef BOARD_WAVESHARE_43C
  tft.setRotation(0);
#else
  tft.setRotation(1);
#endif
  tft.fillScreen(TFT_BLACK);
  tft.setSwapBytes(true);

#ifndef BOARD_WAVESHARE_43C
  tft.startWrite();
  tft.writecommand(0xB1); tft.writedata(0x00); tft.writedata(0x1B);
  tft.writecommand(0xC5); tft.writedata(0x31); tft.writedata(0x3C);
  tft.writecommand(0xC7); tft.writedata(0xC0);
  tft.endWrite();
#endif
}

// Connects to saved Wi-Fi networks or launches the captive setup portal
static void connectWifiOnBoot(WiFiMulti &wifiMulti, int savedWifiCount, const String &savedLabel, bool &triggerTouchCal)
{
  bool wifiConnected = false;
  if (savedWifiCount > 0)
  {
    WiFi.setHostname(otaHostname);
    unsigned long wifiStartMs = millis(), lastDotMs = 0;
    int dotStep = 0;
    while (WiFi.status() != WL_CONNECTED && (millis() - wifiStartMs < 15000UL))
    {
      wifiMulti.run(1500);
#ifndef BOARD_WAVESHARE_43C
      if (!triggerTouchCal && touch.touched() && touch.getPoint().z > TOUCH_MIN_Z)
      {
        triggerTouchCal = true;
        notifyStartupCalibrationQueued();
      }
#endif
      if (millis() - lastDotMs >= 300UL)
      {
        lastDotMs = millis();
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
    WiFi.disconnect(true);
    delay(200);
    WiFi.mode(WIFI_AP_STA);
    WiFiManager wifiManager;
    wifiManager.setDebugOutput(false);
    std::vector<const char *> wmMenu = {"wifi", "exit"};
    wifiManager.setMenu(wmMenu);
    wifiManager.setAPCallback(configModeCallback);
    wifiManager.setBreakAfterConfig(true);
    wifiManager.setConfigPortalTimeout(600);
    wifiManager.setConfigPortalBlocking(false);
    if (!wifiManager.getConfigPortalActive()) wifiManager.startConfigPortal(otaHostname);

    bool portalCancelled = false;
    bool timedOut = runNonBlockingPortal(wifiManager, 600000UL, &portalCancelled);
    if (WiFi.status() != WL_CONNECTED)
    {
      showScreenError("WI-FI ERROR", timedOut ? "Setup portal timed out.\nRestarting in 5s..." : "Wi-Fi setup cancelled.\nRestarting in 5s...", true, 5000);
      ESP.restart();
    }
    saveWifiSlot(WiFi.SSID(), WiFi.psk());
  }
  updateBootStepRow(0, BOOT_STEP_DONE, "Connected to Wi-Fi", WiFi.SSID());
}

// Synchronizes system clock via NTP with automatic HTTPS Date header fallback
static void syncClockOnBoot(bool &triggerTouchCal)
{
  configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "time.cloudflare.com");
  struct tm timeinfo;
  unsigned long ntpStartMs = millis(), lastNtpDotMs = 0, lastHttpFallbackMs = 0;
  int ntpDotStep = 0;
  bool usedHttpFallback = false;

  while (true)
  {
    otaServer.handleClient();
#ifndef BOARD_WAVESHARE_43C
    if (!triggerTouchCal && touch.touched() && touch.getPoint().z > TOUCH_MIN_Z)
    {
      triggerTouchCal = true;
      notifyStartupCalibrationQueued();
    }
#endif


    if (getLocalTime(&timeinfo, 50) && (timeinfo.tm_year + 1900) >= 2024) break;

    unsigned long now = millis();
    if ((now - ntpStartMs >= 8000UL) && (now - lastHttpFallbackMs >= 8000UL))
    {
      lastHttpFallbackMs = now;
      updateBootStepRow(1, BOOT_STEP_WARN, "NTP blocked, trying HTTPS...", "Fetching web time");
      if (syncTimeFromHttpHeader() && getLocalTime(&timeinfo, 50) && (timeinfo.tm_year + 1900) >= 2024)
      {
        usedHttpFallback = true;
        break;
      }
      configTzTime(MY_TZ, "pool.ntp.org", "time.nist.gov", "time.cloudflare.com");
    }

    if (now - lastNtpDotMs >= 300UL)
    {
      lastNtpDotMs = now;
      ntpDotStep = (ntpDotStep % 3) + 1;
      String dots = (ntpDotStep == 1) ? "." : ((ntpDotStep == 2) ? ".." : "...");
      if (now - ntpStartMs < 8000UL)
        updateBootStepRow(1, BOOT_STEP_ACTIVE, "Getting Internet time" + dots, "Syncing UK clock (GMT/BST)");
      else
        updateBootStepRow(1, BOOT_STEP_WARN, "Retrying time sync" + dots, "NTP + HTTPS (" + String((now - ntpStartMs) / 1000UL) + "s)");
    }
    delay(20);
  }

  gUsedHttpTimeFallback = usedHttpFallback;
  char tBuf[24];
  snprintf(tBuf, sizeof(tBuf), "%s%02d:%02d:%02d", usedHttpFallback ? "HTTPS: " : "Synced: ", timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec);
  updateBootStepRow(1, BOOT_STEP_DONE, "Internet time synced", String(tBuf));
  delay(650);
}

// Draws the active primary screen (Formula 1 or Holiday Countdown)
static void renderActiveHomeScreen(bool isArrived)
{
  if (gF1ModeEnabled)
  {
    if (hasF1ScheduleLoaded()) drawF1MainStatic();
    else drawF1SplashScreen();
  }
  else
  {
#ifndef BOARD_WAVESHARE_43C
    tft.fillScreen(TFT_BLACK);
    displaySSIDAndWhen();
#endif
    drawStaticBackgroundImage();
    drawWhere(isArrived);
    if (gWeatherEnabled) drawWeatherBadge();
#ifdef BOARD_WAVESHARE_43C
    extern void drawWaveshareTopAndBottomChrome();
    drawWaveshareTopAndBottomChrome();
#endif
  }
}

#ifdef BOARD_WAVESHARE_43C
static void logS3BootDiagnostics() {
  Serial.println("==================================================");
  Serial.printf("[S3-DIAG] Chip: %s Rev %d (%d cores @ %u MHz)\n",
                ESP.getChipModel(), ESP.getChipRevision(),
                ESP.getChipCores(), ESP.getCpuFreqMHz());
  Serial.printf("[S3-DIAG] Flash: %u MB @ %u MHz (mode %d)\n",
                ESP.getFlashChipSize() / (1024 * 1024),
                ESP.getFlashChipSpeed() / 1000000,
                (int)0 /* S3 ROM flashchip ptr null */);
  Serial.printf("[S3-DIAG] PSRAM: %u / %u bytes free\n",
                ESP.getFreePsram(), ESP.getPsramSize());
  Serial.printf("[S3-DIAG] Heap : %u / %u bytes free (min=%u)\n",
                ESP.getFreeHeap(), ESP.getHeapSize(), ESP.getMinFreeHeap());
  Serial.printf("[S3-DIAG] Display: %dx%d | Reset: %d\n",
                DISP_W, DISP_H, (int)esp_reset_reason());
  Serial.println("==================================================");
}
#endif
void setup()
{
  Serial.begin(115200);
  delay(250);
#ifdef BOARD_WAVESHARE_43C
  Serial.println("[S3-BOOT] setup() start");
  logS3BootDiagnostics();
#endif
  initDisplayHardware();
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

  #ifdef BOARD_WAVESHARE_43C
  LcarsAudio::begin(-1);
#else
  LcarsAudio::begin(AZTOUCH_BEEPER);
#endif
  initTouchscreen();
  readPreferences();
  LcarsAudio::setEnabled(gSoundEnabled);

  bool triggerTouchCal = false;
  connectWifiOnBoot(wifiMulti, savedWifiCount, savedLabel, triggerTouchCal);
  WiFi.setSleep(false);

  if (strcmp(gBgSetting, "builtin") != 0 && strcmp(gBgSetting, "custom") != 0 && !gHasValidFlashBg)
    if (downloadPresetBgToFlash(String(gBgSetting))) loadCustomBgFromFlash();

  gMdnsOk = setupOTA();
  Serial.printf("[NET] IP: http://%s/ | mDNS: http://%s.local/ (mdns=%s)\n", WiFi.localIP().toString().c_str(), otaHostname, gMdnsOk ? "ok" : "fail");
  Serial.println("[S3-STEP] 1: checkAndPromptFirmwareUpdate");
  checkAndPromptFirmwareUpdate();
  Serial.println("[S3-STEP] 2: syncClockOnBoot");
  syncClockOnBoot(triggerTouchCal);

  if (triggerTouchCal) runTouchCalibration();
  Serial.println("[S3-STEP] 3: initSprites & renderActiveHomeScreen");
  tft.fillScreen(TFT_BLACK);

  struct tm holtimeinfo = {};
  holtimeinfo.tm_hour = atoi(gHour); holtimeinfo.tm_min = atoi(gMins);
  holtimeinfo.tm_mday = atoi(gDay);  holtimeinfo.tm_mon = atoi(gMonth) - 1;
  holtimeinfo.tm_year = atoi(gYear) - 1900; holtimeinfo.tm_isdst = -1;
  time_t depEpInit = getDepartureUtcEpoch();
  rawhol = (depEpInit > 0) ? depEpInit : mktime(&holtimeinfo);
  if (rawhol == (time_t)-1)
    showScreenError("DATE ERROR", "Could not parse holiday target date.\nPlease re-run setup.", true, 4000);

  initSprites();
  renderActiveHomeScreen(false);
  {
    Preferences chkP;
    bool firstTime = true;
    if (chkP.begin("holiday", true)) {
      firstTime = !chkP.getBool("welcomed", false);
      chkP.end();
    }
    if (firstTime) {
      if (chkP.begin("holiday", false)) {
        chkP.putBool("welcomed", true);
        chkP.end();
      }
      const bool big = (DISP_W >= 600);
      int16_t boxW = big ? 580 : 296;
      int16_t boxH = big ? 110 : 62;
      int16_t boxX = (DISP_W - boxW) / 2;
      int16_t boxY = (DISP_H - boxH) / 2;
      tft.fillRoundRect(boxX, boxY, boxW, boxH, 12, 0x0842);
      tft.drawRoundRect(boxX, boxY, boxW, boxH, 12, 0x07FF);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(0x07FF, 0x0842);
      tft.drawString("Welcome! Setup Complete", DISP_W / 2, boxY + (big ? 32 : 18), big ? 4 : 2);
      tft.setTextColor(TFT_WHITE, 0x0842);
      tft.drawString(big ? "Swipe down or tap Settings to set your date" : "Tap gear icon (top-right) to set your date", DISP_W / 2, boxY + (big ? 74 : 42), big ? 4 : 2);
      tft.setTextDatum(TL_DATUM);
      delay(3500);
      renderActiveHomeScreen(false);
    }
  }
  lastWeatherFetchMs = millis();
  startBackgroundWeatherFetch();
  if (gF1ModeEnabled) startBackgroundF1Fetch(true);

  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();
}

// Processes background F1 and weather fetches and redraws when new data arrives
static void updateBackgroundFetches(bool isArrived, bool &lastF1ModeState, unsigned long &lastF1FetchMs, unsigned long &lastF1SplashTickMs, time_t &lastRenderedSec)
{
  if (gF1ModeEnabled)
  {
    if (!lastF1ModeState)
    {
      gSelectedF1Round = -1;
      renderActiveHomeScreen(isArrived);
      lastRenderedSec = 0;
    }
    if (f1FetchInProgress && !gF1MainScreenDrawn && !inDimClockMode && (millis() - lastF1SplashTickMs >= 250UL))
    {
      lastF1SplashTickMs = millis();
      updateF1SplashProgress();
    }

    bool calReady = hasF1CalendarLoaded();
    unsigned long f1Interval = calReady ? WEATHER_INTERVAL_MS : 10000UL;
    if (WiFi.status() == WL_CONNECTED && (!lastF1ModeState || (!f1FetchInProgress && (lastF1FetchMs == 0 || (millis() - lastF1FetchMs >= f1Interval)))))
    {
      lastF1FetchMs = millis();
      if (!calReady) { topTimeSprite.deleteSprite(); countdownFgSprite.deleteSprite(); }
      startBackgroundF1Fetch(true);
    }

    if (f1ReadyToDraw)
    {
      f1ReadyToDraw = false;
      initSprites();
      static bool testedF1AudioOnce = false;
      if (hasF1ScheduleLoaded() && !testedF1AudioOnce) { testedF1AudioOnce = true; playF1StartingLightsSequence(); }
      if (!inDimClockMode) { renderActiveHomeScreen(isArrived); lastRenderedSec = 0; }
    }
  }
  else if (lastF1ModeState && !inDimClockMode)
  {
    renderActiveHomeScreen(isArrived);
    lastRenderedSec = 0;
  }
  lastF1ModeState = gF1ModeEnabled;

  extern portMUX_TYPE gWeatherMux;
  bool hasWxTemp = false;
  taskENTER_CRITICAL(&gWeatherMux);
  hasWxTemp = (weatherTempStr.length() > 0);
  taskEXIT_CRITICAL(&gWeatherMux);
  unsigned long wxInterval = (!hasWxTemp && !weatherGeoFailed) ? 120000UL : WEATHER_INTERVAL_MS;
  if (!weatherFetchInProgress && (millis() - lastWeatherFetchMs >= wxInterval))
  {
    lastWeatherFetchMs = millis();
    startBackgroundWeatherFetch();
  }
  if (weatherReadyToDraw)
  {
    weatherReadyToDraw = false;
    if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen) drawWeatherBadge();
  }
}

// Handles all touchscreen interactions on the primary Holiday and Formula 1 screens
#ifdef BOARD_WAVESHARE_43C
#include <stdint.h>
extern bool handleWaveshareTopAndDockTouch(uint16_t tx, uint16_t ty);
#endif
static void handleMainScreenTouch(uint16_t tx, uint16_t ty, bool freshTap, bool isArrived, bool blinkState, time_t rawlocal, time_t nowUtc, time_t &lastRenderedSec)
{
#ifdef BOARD_WAVESHARE_43C
  extern bool gWsTopMenuOpen;
  if (!freshTap && gWsTopMenuOpen && !inDimClockMode && !isWeatherPopupOpen)
  {
    if (ty >= 50 && ty <= 144 && tx >= 180 && tx <= 620)
    {
      if (handleWaveshareTopAndDockTouch(tx, ty))
      {
        extern void drawWaveshareTopAndBottomChrome();
        drawWaveshareTopAndBottomChrome();
      }
    }
    return;
  }
#endif

  if (!freshTap) return;
  gTotalTaps++;
  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();

  if (inDimClockMode || currentBacklightLevel == 0)
  {
    isClockModePillVisible = false; isForecastPillVisible = false;
    if (gF1ModeEnabled) gSelectedF1Round = -1;
    wakeFromDimClockMode(isArrived);
    renderActiveHomeScreen(isArrived);
    lastRenderedSec = 0;
    return;
  }

#ifdef BOARD_WAVESHARE_43C
  if (!isWeatherPopupOpen)
  {
    bool wasMenuOpen = gWsTopMenuOpen;
    bool wasF1 = gF1ModeEnabled;
    bool wasWx = gWeatherEnabled;
    bool wasRainPct = gRainAsPercent;
    if (handleWaveshareTopAndDockTouch(tx, ty))
    {
      bool modeChanged = (wasF1 != gF1ModeEnabled) || (wasWx != gWeatherEnabled) || (wasRainPct != gRainAsPercent);
      if (wasRainPct != gRainAsPercent) { extern void invalidateWeatherRibbonCache(); invalidateWeatherRibbonCache(); } if ((wasMenuOpen && !gWsTopMenuOpen) || modeChanged)
      {
        renderActiveHomeScreen(isArrived);
      }
      extern void drawWaveshareTopAndBottomChrome();
      drawWaveshareTopAndBottomChrome();
      lastRenderedSec = 0;
      return;
    }
  }
#else
  if (!isWeatherPopupOpen && ty <= 40)
  {
    if (tx <= 45)
    {
      isClockModePillVisible = false; isForecastPillVisible = false;
      openWifiSetupDirect(isArrived);
      lastRenderedSec = 0;
      return;
    }
    if (tx >= (DISP_W - 90))
    {
      isClockModePillVisible = false; isForecastPillVisible = false;
      playBeep(880, 60);
      openInAppSetup();
      if (gF1ModeEnabled) { gSelectedF1Round = -1; renderActiveHomeScreen(isArrived); }
      lastRenderedSec = 0;
      return;
    }
  }
#endif

  if (gF1ModeEnabled && ty >= ((DISP_W >= 600) ? 220 : 110) && ty <= ((DISP_W >= 600) ? 324 : 162) && hasF1ScheduleLoaded())
  {
    int delta = (tx <= ((DISP_W >= 600) ? 90 : 46)) ? -1 : ((tx >= (DISP_W - ((DISP_W >= 600) ? 90 : 46))) ? 1 : 0);
    if (delta != 0 && stepSelectedF1Round(delta))
    {
      playBeep((delta < 0) ? 880 : 1047, 40);
      time_t targetEp = getSelectedF1TargetEpoch(nowUtc);
      int totalSecs = (targetEp > nowUtc) ? (int)difftime(targetEp, nowUtc) : 0;
      drawF1MainCountdown(totalSecs / 86400, (totalSecs % 86400) / 3600, (totalSecs % 3600) / 60, totalSecs % 60, blinkState, rawlocal);
      drawF1RoundPanel();
      lastRenderedSec = rawlocal;
    }
    return;
  }

  if (gF1ModeEnabled && ty >= ((DISP_W >= 600) ? 330 : 166) && ty <= ((DISP_W >= 600) ? 400 : (DISP_H - 4)) && hasF1ScheduleLoaded())
  {
    playBeep(1047, 50);
    openF1HubScreen();
    renderActiveHomeScreen(isArrived);
    lastInteractionMillis = millis(); lastBacklightBoostMs = millis(); lastRenderedSec = 0;
    return;
  }

  if (!gF1ModeEnabled && handleWeatherForecastTouch(tx, ty))
  {
    if (isWeatherPopupOpen) isClockModePillVisible = false; else hideClockModePill();
    playBeep(880, 45);
    lastRenderedSec = 0;
    return;
  }

  if (!gF1ModeEnabled && !isWeatherPopupOpen && ty >= COUNTDOWN_Y && ty <= (COUNTDOWN_Y + COUNTDOWN_H))
  {
    cycleCountdownClockMode(isArrived);
    lastRenderedSec = 0;
  }
}

void loop()
{
#ifdef BOARD_WAVESHARE_43C
  {
    uint16_t escX = 0, escY = 0;
    if (gF1ModeEnabled && getTouchPixel(escX, escY) && escX >= (DISP_W - 150) && escY <= 95) {
      gF1ModeEnabled = false;
      gAbortActiveSubScreen = true;
      drawStaticBackgroundImage();
      displaySSIDAndWhen();
      drawWeatherBadge();
      drawWhere(true);
      delay(180);
      return;
    }
  }
#endif
  static time_t lastRenderedSec = 0;
  static bool blinkState = false;
  static unsigned long lastWifiCheckMs = 0, lastF1FetchMs = 0, lastF1SplashTickMs = 0;
  static bool firstLoopInit = true, lastF1ModeState = false;

  if (firstLoopInit)
  {
    firstLoopInit = false;
    lastF1ModeState = gF1ModeEnabled;
    if (gF1ModeEnabled) lastF1FetchMs = millis();
  }

  unsigned long loopStartMs = millis();
  gLoopCount++;
  updateTelemetry();
  otaServer.handleClient();
  if (otaInProgress) return;

  LcarsAudio::update();
  updateF1Audio();

  if (WiFi.status() != WL_CONNECTED && (millis() - lastWifiCheckMs >= 30000UL))
  {
    lastWifiCheckMs = millis();
    WiFi.reconnect();
  }

  struct tm timeinfo;
  if (!getLocalTime(&timeinfo, 100)) { delay(200); return; }

  time_t rawlocal = mktime(&timeinfo), nowUtc = time(nullptr);
  time_t depUtc = getDepartureUtcEpoch();
  double diffSecs = (depUtc > 0) ? difftime(depUtc, nowUtc) : difftime(rawhol, rawlocal);
  if (diffSecs < 0) diffSecs = 0;
  bool isArrived = (getHolidayState(nowUtc) == HOLIDAY_ACTIVE);
  if (gF1ModeEnabled)
  {
    time_t targetEp = getSelectedF1TargetEpoch(nowUtc);
    diffSecs = (targetEp > nowUtc) ? difftime(targetEp, nowUtc) : 0;
  }

#ifdef BOARD_WAVESHARE_43C
  extern void updateWaveshareGestures();
  extern int8_t consumeWaveshareSwipe();
  extern bool gWsTopMenuOpen;
  extern void wakeWaveshareDock();
  updateWaveshareGestures();
  int8_t swipeDir = consumeWaveshareSwipe();
  if (swipeDir != 0 && !inDimClockMode && !isWeatherPopupOpen)
  {
    lastInteractionMillis = millis();
    lastBacklightBoostMs = millis();
    if (swipeDir == 1) { gWsTopMenuOpen = true; extern void drawWaveshareTopAndBottomChrome(); drawWaveshareTopAndBottomChrome(); lastRenderedSec = 0; }
    else if (swipeDir == 2) { gWsTopMenuOpen = false; wakeWaveshareDock(); }
    else if (swipeDir == 3 || swipeDir == 4)
    {
      if (gF1ModeEnabled && hasF1ScheduleLoaded())
      {
        int delta = (swipeDir == 3) ? 1 : -1;
        if (stepSelectedF1Round(delta)) { drawF1RoundPanel(); lastRenderedSec = 0; }
      }
      else
      {
        gF1ModeEnabled = !gF1ModeEnabled;
        if (gF1ModeEnabled) gSelectedF1Round = -1;
        prefs.begin("display", false);
        prefs.putBool("formula1_mode", gF1ModeEnabled);
        prefs.end();
        renderActiveHomeScreen(isArrived);
        lastRenderedSec = 0;
      }
    }
  }
#endif

  extern volatile int gVirtualSwipeSteps;
  uint16_t tx = 0, ty = 0;
  bool touching = (gVirtualSwipeSteps > 0) ? false : getTouchPixel(tx, ty);
  bool freshTap = touching && !touchWasDown;
  touchWasDown = touching;

  if (isClockModePillVisible && (millis() - clockModePillShownMs >= 2500UL))
  {
    if (!gF1ModeEnabled && !isWeatherPopupOpen) hideClockModePill(); else isClockModePillVisible = false;
  }
  if (isForecastPillVisible && (millis() - forecastPillShownMs >= 2500UL))
  {
    if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen) hideForecastPill(); else isForecastPillVisible = false;
  }
  if (pendingCloudOtaUrl.length() > 0) { String url = pendingCloudOtaUrl; pendingCloudOtaUrl = ""; triggerCloudOTAFromWeb(url); }

  if (gSettingsUpdatedRedraw) { extern void invalidateWeatherRibbonCache(); invalidateWeatherRibbonCache(); } if (gSettingsUpdatedRedraw)
  {
    gSettingsUpdatedRedraw = false;
    lastInteractionMillis = millis(); lastBacklightBoostMs = millis();
    isClockModePillVisible = false; isForecastPillVisible = false; isWeatherPopupOpen = false; inDimClockMode = false;
    LcarsAudio::beepConfirm();
    initSprites();
    renderActiveHomeScreen(isArrived);
    lastRenderedSec = 0;
  }

  updateAutoBacklight(isArrived);
  updateBackgroundFetches(isArrived, lastF1ModeState, lastF1FetchMs, lastF1SplashTickMs, lastRenderedSec);

  if (isWeatherPopupOpen && (millis() - weatherPopupOpenedMs >= 15000UL)) { closeWeatherDetailPopup(isArrived); lastRenderedSec = 0; }
  handleMainScreenTouch(tx, ty, freshTap, isArrived, blinkState, rawlocal, nowUtc, lastRenderedSec);
#ifdef BOARD_WAVESHARE_43C
  if (!inDimClockMode && !isWeatherPopupOpen)
  {
    extern void tickWaveshareDockAutoHide(bool isArrived);
    extern bool gWsDockAnimating;
    extern void drawWaveshareTopAndBottomChrome();
    tickWaveshareDockAutoHide(isArrived);
    if (gWsDockAnimating) {
      int totalSecsAnim = (int)ceil(diffSecs);
      int dDaysA = totalSecsAnim / 86400, dHrsA = (totalSecsAnim % 86400) / 3600, dMinsA = (totalSecsAnim % 3600) / 60, rSecsA = totalSecsAnim % 60;
      if (!gF1ModeEnabled) {
        drawWhere(isArrived);
        drawHourlyForecastBar();
        drawCountdownLeft(dDaysA, dHrsA, dMinsA, rSecsA, blinkState, isArrived, rawlocal);
      }
      drawWaveshareTopAndBottomChrome();
    }
  }
#endif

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
        isClockModePillVisible = false; isForecastPillVisible = false; isWeatherPopupOpen = false;
        if (inDimClockMode || currentBacklightLevel == 0) wakeFromDimClockMode(true); else { drawWhere(true); drawWeatherBadge(); }
        playHolidayFanfare();
      }
    }

    int totalSecs = (int)ceil(diffSecs);
    int dDays = totalSecs / 86400, dHrs = (totalSecs % 86400) / 3600, dMins = (totalSecs % 3600) / 60, rSecs = totalSecs % 60;
    bool blockBgRedraw = false;
#ifdef BOARD_WAVESHARE_43C
    extern bool gWsTopMenuOpen;
    blockBgRedraw = gWsTopMenuOpen;
#endif
    if (!f1FetchInProgress && !blockBgRedraw)
    {
      if (gF1ModeEnabled && !inDimClockMode)
      {
        if (hasF1ScheduleLoaded() && gF1MainScreenDrawn) drawF1MainCountdown(dDays, dHrs, dMins, rSecs, blinkState, rawlocal);
      }
      else if (!isWeatherPopupOpen)
      {
        static int sRedrawHdr = 0;
        if ((sRedrawHdr++ % 30) == 0) { drawWhere(isArrived); }
        drawCountdownLeft(dDays, dHrs, dMins, rSecs, blinkState, isArrived, rawlocal);
      }
#ifndef BOARD_WAVESHARE_43C
      if (!gF1ModeEnabled && !inDimClockMode) displayCurrentTimeSprite(rawlocal);
#endif
    }
#ifdef BOARD_WAVESHARE_43C
    if (!inDimClockMode && !isWeatherPopupOpen)
    {
      extern void drawWaveshareTopAndBottomChrome();
      drawWaveshareTopAndBottomChrome();
    }
#endif
  }

  #ifdef BOARD_WAVESHARE_43C
  if (!gF1ModeEnabled && !inDimClockMode) {
    float maxWxS = 1400.0f;
    extern void stepWaveshareWeatherMomentum();
    stepWaveshareWeatherMomentum();
  }
#endif
  uint32_t elapsedMs = millis() - loopStartMs;
  if (elapsedMs > gMaxLoopMs) gMaxLoopMs = elapsedMs;
  #ifdef BOARD_WAVESHARE_43C
  extern bool tickWeatherRibbonInertia();
  extern bool isWaveshareTouchActive();
  bool wxGliding = tickWeatherRibbonInertia();
  extern bool gWsDockAnimating; bool fastCadence = (wxGliding || gWsDockAnimating || isWaveshareTouchActive());
  delay(fastCadence ? 1 : 25);
#else
  #ifdef BOARD_WAVESHARE_43C
  extern bool isWaveshareTouchOrInertiaActive();
  if (isWaveshareTouchOrInertiaActive()) { delay(1); } else { delay(25); }
#else
  delay(25);
#endif
#endif
}


