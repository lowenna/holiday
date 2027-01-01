#include "boot_wifi.h"
#include "display_config.h"
#include "ui_widgets.h"
#include "nvs_config.h"
#include "touch_backlight.h"
#include "holiday_ui.h"
#include "audio.h"
#include "f1.h"
#include "fw_version.h"
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <WiFi.h>
#include <WiFiMulti.h>
#include <WebServer.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <sys/time.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern char otaHostname[24];
extern bool gWeatherEnabled;
extern unsigned long lastInteractionMillis;
extern unsigned long lastBacklightBoostMs;
extern int gSelectedF1Round;
extern void playBeep(uint16_t freq, uint16_t durMs);
extern time_t utcTmToEpoch(const struct tm &t);
extern void drawWeatherBadge();

static volatile uint32_t gIdleCountCore0 = 0;
static volatile uint32_t gIdleCountCore1 = 0;
uint8_t gCpu0LoadPct = 0;
uint8_t gCpu1LoadPct = 0;
uint32_t gLoopCount = 0;
uint32_t gLoopHz = 0;
uint32_t gMaxLoopMs = 0;
uint32_t gTotalTaps = 0;

uint8_t &gCpuLoad0Pct = gCpu0LoadPct;
uint8_t &gCpuLoad1Pct = gCpu1LoadPct;
uint32_t &gLoopsPerSec = gLoopHz;
uint32_t &gPeakLoopMs = gMaxLoopMs;
uint32_t &gTotalTouchTaps = gTotalTaps;

// Low-priority idle counter pinned to Core 0
static void idleTaskCore0(void *pvParameters)
{
  (void)pvParameters;
  for (;;)
  {
    gIdleCountCore0++;
    if ((gIdleCountCore0 & 0x3FFF) == 0) vTaskDelay(1);
  }
}

// Low-priority idle counter pinned to Core 1
static void idleTaskCore1(void *pvParameters)
{
  (void)pvParameters;
  for (;;)
  {
    gIdleCountCore1++;
    if ((gIdleCountCore1 & 0x3FFF) == 0) vTaskDelay(1);
  }
}

// Spawns idle monitor tasks on both cores
void initCpuTelemetry()
{
  xTaskCreatePinnedToCore(idleTaskCore0, "idleMon0", 1024, nullptr, tskIDLE_PRIORITY, nullptr, 0);
  xTaskCreatePinnedToCore(idleTaskCore1, "idleMon1", 1024, nullptr, tskIDLE_PRIORITY, nullptr, 1);
}

// Samples idle rates every 500ms to compute CPU percentages and loop Hz
void updateTelemetry()
{
  static unsigned long lastSampleMs = 0;
  static uint32_t lastIdle0 = 0, lastIdle1 = 0;
  static uint32_t maxIdleRate0 = 1000, maxIdleRate1 = 1000;

  unsigned long now = millis();
  if (lastSampleMs == 0)
  {
    lastSampleMs = now;
    lastIdle0 = gIdleCountCore0;
    lastIdle1 = gIdleCountCore1;
    return;
  }

  unsigned long dt = now - lastSampleMs;
  if (dt < 500UL) return;

  uint32_t curIdle0 = gIdleCountCore0, curIdle1 = gIdleCountCore1;
  uint32_t rate0 = (uint32_t)(((curIdle0 - lastIdle0) * 1000ULL) / dt);
  uint32_t rate1 = (uint32_t)(((curIdle1 - lastIdle1) * 1000ULL) / dt);
  if (rate0 > maxIdleRate0) maxIdleRate0 = rate0;
  if (rate1 > maxIdleRate1) maxIdleRate1 = rate1;

  gCpu0LoadPct = (uint8_t)constrain(100 - (int)((rate0 * 100UL) / maxIdleRate0), 0, 100);
  gCpu1LoadPct = (uint8_t)constrain(100 - (int)((rate1 * 100UL) / maxIdleRate1), 0, 100);
  gLoopHz = (uint32_t)((gLoopCount * 1000ULL) / dt);
  gLoopCount = 0;

  lastIdle0 = curIdle0;
  lastIdle1 = curIdle1;
  lastSampleMs = now;
}

// Accumulates loop iteration counts and peak latency from modal sub-screens
void updateCpuAndLoopStats(uint32_t localLoops, uint32_t localPeakMs)
{
  gLoopCount += localLoops;
  if (localPeakMs > gMaxLoopMs) gMaxLoopMs = localPeakMs;
  updateTelemetry();
}


static BootStepState gBootRowLastState[2] = {(BootStepState)-1, (BootStepState)-1};

// Draws the Wi-Fi arc icon inside the boot status card
static void drawBootWifiIcon(int cx, int cy, uint16_t col)
{
  tft.fillRect(cx - 18, cy - 18, 36, 36, UI_CARD);
  tft.drawArc(cx, cy + 10, 22, 19, 135, 225, col, UI_CARD);
  tft.drawArc(cx, cy + 10, 15, 12, 135, 225, col, UI_CARD);
  tft.drawArc(cx, cy + 10, 8, 5, 135, 225, col, UI_CARD);
  tft.fillCircle(cx, cy + 10, 3, col);
}

// Draws the NTP clock icon inside the boot status card
static void drawBootClockIcon(int cx, int cy, uint16_t col)
{
  tft.fillRect(cx - 18, cy - 18, 36, 36, UI_CARD);
  tft.drawCircle(cx, cy, 15, col);
  tft.drawCircle(cx, cy, 14, col);
  tft.drawLine(cx, cy, cx - 6, cy - 6, col);
  tft.drawLine(cx + 1, cy, cx - 5, cy - 6, col);
  tft.drawLine(cx, cy, cx + 8, cy - 7, col);
  tft.drawLine(cx, cy + 1, cx + 8, cy - 6, col);
  tft.fillCircle(cx, cy, 2, col);
}

// Updates a boot progress row (0 = Wi-Fi, 1 = Time Sync) without full-card flicker
void updateBootStepRow(int rowIndex, BootStepState state, const String &line1, const String &line2)
{
  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t cardX = big ? 40 : 10;
  const int16_t cardW = DISP_W - (cardX * 2);
  const int16_t cardH = big ? 120 : 66;
  const int16_t cardY = big ? ((rowIndex == 0) ? 76 : 216) : ((rowIndex == 0) ? 38 : 114);
  const int16_t rowCenterY = cardY + (cardH / 2);
  const int16_t iconX = cardX + (big ? 54 : 34);
  const int16_t textX = cardX + (big ? 105 : 68);
  const int16_t maxTextW = (cardX + cardW) - textX - 16;

  uint16_t cardBorder = UI_BORDER, iconCol = UI_TEXT_MUTED, titleCol = TFT_SILVER, subCol = UI_TEXT_MUTED;
  if (state == BOOT_STEP_ACTIVE) { cardBorder = UI_ACCENT_DK; iconCol = UI_ACCENT; titleCol = TFT_WHITE; subCol = UI_ACCENT; }
  else if (state == BOOT_STEP_WARN) { cardBorder = TFT_ORANGE; iconCol = TFT_YELLOW; titleCol = TFT_YELLOW; subCol = TFT_WHITE; }
  else if (state == BOOT_STEP_DONE) { cardBorder = UI_SUCCESS_DK; iconCol = UI_SUCCESS; titleCol = UI_SUCCESS; subCol = TFT_WHITE; }

  if (rowIndex < 0 || rowIndex > 1 || gBootRowLastState[rowIndex] != state)
  {
    if (rowIndex >= 0 && rowIndex <= 1) gBootRowLastState[rowIndex] = state;
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 10, UI_CARD);
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 10, cardBorder);
    if (rowIndex == 0) drawBootWifiIcon(iconX, rowCenterY, iconCol);
    else drawBootClockIcon(iconX, rowCenterY, iconCol);
  }

  tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM); tft.setTextPadding(maxTextW);
  const int16_t dy = big ? 26 : 17;
  if (line2.length() > 0)
  {
    tft.setTextColor(titleCol, UI_CARD); tft.drawString(line1, textX, rowCenterY - dy, fnt);
    tft.setTextColor(subCol, UI_CARD); tft.drawString(line2, textX, rowCenterY + (big ? 6 : 3), fnt);
  }
  else
  {
    tft.setTextColor(titleCol, UI_CARD); tft.drawString(line1, textX, rowCenterY - (big ? 12 : 8), fnt);
  }
  tft.setTextPadding(0);
}

// Draws the initial Startup screen with firmware badge and calibration hint
void drawBootWelcomeScreen(const String &savedSsid)
{
  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  gBootRowLastState[0] = (BootStepState)-1;
  gBootRowLastState[1] = (BootStepState)-1;
  drawModernHeader("Startup");

  tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM); tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  #ifdef BOARD_WAVESHARE_43C
  const char *hwTag = !tft.hasTouchHardware() ? "S3 Headless" : (tft.isWaveshare43C() ? "4.3C" : "4.3B");
  String verBadge = String(hwTag) + "  v" + String(FW_VERSION);
#else
  String verBadge = "v" + String(FW_VERSION);
#endif
  tft.drawString(verBadge, DISP_W - 14, hdrH / 2, fnt);
  tft.setTextDatum(TL_DATUM);

  if (savedSsid.length() > 0)
    updateBootStepRow(0, BOOT_STEP_ACTIVE, "Connecting to Wi-Fi", savedSsid + ".");
  else
    updateBootStepRow(0, BOOT_STEP_WARN, "No saved Wi-Fi", "Starting " + String(otaHostname) + "...");

  updateBootStepRow(1, BOOT_STEP_PENDING, "Waiting for network...", "Time sync pending");
  tft.drawFastHLine(big ? 40 : 10, DISP_H - (big ? 86 : 48), DISP_W - (big ? 80 : 20), UI_BORDER);
  tft.setTextDatum(MC_DATUM); tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString(big ? "ESP32-S3 Ready" : "Tap screen to calibrate touch", DISP_W / 2, DISP_H - (big ? 44 : 26), fnt);
  tft.setTextDatum(TL_DATUM);
}

// Draws the SoftAP Wi-Fi setup QR code and instructions screen
void drawSetupPortalScreen(const String &apName, bool isFirstBoot)
{
  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t qrX = big ? 36 : 10;
  const int16_t qrY = hdrH + (big ? 24 : 10);
  const int16_t qrSz = big ? 240 : 104;
  drawModernHeader("WiFi Setup");
  drawQrCodeCard(qrX, qrY, qrSz, "WIFI:T:nopass;S:" + apName + ";;");

  const int16_t rx = qrX + qrSz + (big ? 28 : 10), maxW = DISP_W - rx - (big ? 24 : 8);
  const int16_t lineH = big ? 34 : 18;
  tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(TL_DATUM);

  auto drawPara = [&](const String &text, const String &tok, int16_t startY) -> int16_t {
    int16_t curY = startY;
    String line = "";
    int start = 0;
    auto renderLine = [&](const String &ln, int16_t yPos) {
      int hl = (tok.length() > 0) ? ln.indexOf(tok) : -1;
      if (hl >= 0)
      {
        String pre = ln.substring(0, hl), post = ln.substring(hl + tok.length());
        tft.setTextColor(TFT_WHITE, UI_BG); tft.drawString(pre, rx, yPos, fnt);
        int16_t pw = tft.textWidth(pre, fnt);
        tft.setTextColor(UI_ACCENT, UI_BG); tft.drawString(tok, rx + pw, yPos, fnt);
        if (post.length() > 0) { tft.setTextColor(TFT_WHITE, UI_BG); tft.drawString(post, rx + pw + tft.textWidth(tok, fnt), yPos, fnt); }
      }
      else { tft.setTextColor(TFT_WHITE, UI_BG); tft.drawString(ln, rx, yPos, fnt); }
    };
    while (start < (int)text.length())
    {
      int sp = text.indexOf(' ', start);
      String word = (sp < 0) ? text.substring(start) : text.substring(start, sp);
      String test = (line.length() == 0) ? word : (line + " " + word);
      if (tft.textWidth(test, fnt) <= maxW) line = test;
      else { renderLine(line, curY); curY += lineH; line = word; }
      if (sp < 0) break;
      start = sp + 1;
    }
    if (line.length() > 0) { renderLine(line, curY); curY += lineH; }
    return curY;
  };

  int16_t nextY = drawPara("Scan QR, or connect to " + apName + " on your phone/PC's WiFi.", apName, qrY) + (big ? 16 : 8);
  drawPara("Wait up to 20s, or browse to http://192.168.4.1.", "192.168.4.1", nextY);

  if (!isFirstBoot)
  {
    const int16_t footY = DISP_H - (big ? 74 : 51);
    const int16_t backW = big ? 160 : 86, backH = big ? 52 : 34;
    const int16_t backX = DISP_W - backW - (big ? 20 : 10), backY = footY + (big ? 12 : 8);
    tft.drawFastHLine(big ? 20 : 10, footY, DISP_W - (big ? 40 : 20), UI_BORDER);
    int16_t cx = big ? 36 : 24, by = backY + backH - (big ? 14 : 8);
    tft.fillCircle(cx, by, 2, UI_TEXT_MUTED);
    for (int r = 7; r <= 17; r += 5)
      for (int deg = -48; deg <= 48; deg += 3)
      {
        float rad = deg * 0.01745329f;
        int16_t px = cx + (int16_t)roundf(sinf(rad) * r), py = by - (int16_t)roundf(cosf(rad) * r);
        tft.drawPixel(px, py, UI_TEXT_MUTED); tft.drawPixel(px, py - 1, UI_TEXT_MUTED);
      }
    drawModernButton(backX, backY, backW, backH, "Back", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);
  }
  tft.setTextDatum(TL_DATUM);
}

// Polls WiFiManager non-blockingly while watching for connection or Back button tap
bool runNonBlockingPortal(WiFiManager &wm, unsigned long timeoutMs, bool *outCancelled)
{
  if (outCancelled) *outCancelled = false;
  unsigned long startMs = millis();
  bool wasTouching = true;
  uint16_t tx, ty;

  while (millis() - startMs < timeoutMs)
  {
    wm.process();
    LcarsAudio::update();

    if (WiFi.status() == WL_CONNECTED)
    {
      String ssid = WiFi.SSID().length() > 0 ? WiFi.SSID() : wm.getWiFiSSID(true);
      String pass = WiFi.psk().length() > 0 ? WiFi.psk() : wm.getWiFiPass(true);
      saveWifiSlot(ssid, pass);
      wm.stopConfigPortal();
      return false;
    }

    const bool big = (DISP_W >= 600);
    const int16_t footY = DISP_H - (big ? 74 : 51);
    const int16_t backW = big ? 160 : 86, backH = big ? 52 : 34;
    const int16_t backX = DISP_W - backW - (big ? 20 : 10), backY = footY + (big ? 12 : 8);
    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && tx >= backX && tx <= (backX + backW) && ty >= backY && ty <= (backY + backH))
    {
      playBeep(440, 60);
      drawModernButton(backX, backY, backW, backH, "Wait...", UI_CARD_ALT, UI_BORDER, UI_TEXT_MUTED);
      wm.stopConfigPortal();
      if (outCancelled) *outCancelled = true;
      return false;
    }
    wasTouching = touching;
    delay(25);
  }

  wm.stopConfigPortal();
  return true;
}

// WiFiManager callback triggered when entering AP setup mode
void configModeCallback(WiFiManager *myWiFiManager)
{
  drawSetupPortalScreen(myWiFiManager->getConfigPortalSSID(), false);
}

// Opens the Wi-Fi SoftAP setup portal directly from the main screen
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
    if (WiFi.SSID().length() > 0) saveWifiSlot(WiFi.SSID(), WiFi.psk());
  }
  else
  {
    WiFi.mode(WIFI_STA);
    WiFiMulti wmReconnect;
    String dummyLbl;
    if (loadSavedWifiSlots(wmReconnect, dummyLbl) > 0) wmReconnect.run(5000);
  }
  otaServer.begin();

  if (gF1ModeEnabled)
  {
    gSelectedF1Round = -1;
    if (hasF1ScheduleLoaded()) drawF1MainStatic();
    else drawF1SplashScreen();
  }
  else
  {
    tft.fillScreen(TFT_BLACK);
    displaySSIDAndWhen();
    drawStaticBackgroundImage();
    drawWhere(isArrived);
    if (gWeatherEnabled) drawWeatherBadge();
  }
  lastInteractionMillis = millis();
  lastBacklightBoostMs = millis();
}

// Fallback UTC clock sync via HTTP/HTTPS Date header when UDP NTP is blocked
bool syncTimeFromHttpHeader()
{
  const char *urls[] = {"http://google.com", "https://google.com"};
  const char *months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

  for (int u = 0; u < 2; u++)
  {
    HTTPClient http;
    http.setTimeout(4000);
    const char *headerKeys[] = {"Date"};
    http.collectHeaders(headerKeys, 1);

    WiFiClient plainClient;
    WiFiClientSecure secClient;
    bool begun = (u == 0) ? http.begin(plainClient, urls[u]) : (secClient.setInsecure(), http.begin(secClient, urls[u]));
    if (!begun) continue;

    int code = http.sendRequest("HEAD");
    String dateHdr = http.header("Date");
    http.end();

    if (code > 0 && dateHdr.length() >= 25)
    {
      int commaIdx = dateHdr.indexOf(',');
      String d = (commaIdx >= 0) ? dateHdr.substring(commaIdx + 1) : dateHdr;
      d.trim();

      int mon = -1;
      String monStr = d.substring(3, 6);
      for (int m = 0; m < 12; m++) if (monStr.equalsIgnoreCase(months[m])) { mon = m; break; }

      int day = d.substring(0, 2).toInt(), year = d.substring(7, 11).toInt();
      if (mon >= 0 && year >= 2024 && day >= 1 && day <= 31)
      {
        struct tm utcTm = {};
        utcTm.tm_year = year - 1900; utcTm.tm_mon = mon; utcTm.tm_mday = day;
        utcTm.tm_hour = d.substring(12, 14).toInt();
        utcTm.tm_min = d.substring(15, 17).toInt();
        utcTm.tm_sec = d.substring(18, 20).toInt();

        struct timeval tv = {.tv_sec = utcTmToEpoch(utcTm), .tv_usec = 0};
        settimeofday(&tv, nullptr);
        return true;
      }
    }
  }
  return false;
}

#ifdef BOARD_WAVESHARE_43C
static void drawWaveshareFlowBoot(int pct, const String &subText)
{
  tft.fillScreen(0x0410);
  for (int i = 0; i < 3; i++)
  {
    uint16_t col = (i == 0) ? 0x055B : ((i == 1) ? 0x03B5 : 0x022D);
    for (int px = 0; px < DISP_W; px += 4)
    {
      int py = 285 + i * 24 + (int)(sinf(px * 0.012f + i * 1.1f + pct * 0.08f) * 16.0f);
      tft.fillCircle(px, py, 2, col);
    }
  }
  tft.drawCircle(DISP_W / 2, 165, 48, 0x07FF);
  tft.drawCircle(DISP_W / 2, 165, 46, 0x07FF);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, 0x0410);
  tft.drawString("Holiday & F1", DISP_W / 2, 248, 4);
  tft.setTextColor(0x867D, 0x0410);
  tft.drawString(subText, DISP_W / 2, 282, 4);

  int barW = 420, barX = (DISP_W - barW) / 2, barY = 340;
  tft.fillRoundRect(barX, barY, barW, 12, 6, 0x10A4);
  int fillW = max(12, (barW * constrain(pct, 0, 100)) / 100);
  tft.fillRoundRect(barX, barY, fillW, 12, 6, 0x07FF);
}
#endif

#ifdef BOARD_WAVESHARE_43C
#include <WiFi.h>
void openWaveshareOnScreenWifi() {
  if (!tft.hasTouchHardware()) {
    Serial.println("[S3-DIAG] Headless S3 detected (no GT911) -> skipping on-screen Wi-Fi picker for SoftAP");
    return;
  }
  tft.fillScreen(TFT_BLACK);
  tft.fillRect(0, 0, DISP_W, 56, 0x10A2);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_CYAN, 0x10A2);
  tft.drawString("Select Wi-Fi Network", 24, 28, 4);

  tft.fillRoundRect(DISP_W - 136, 10, 116, 36, 8, 0x2104);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, 0x2104);
  tft.drawString("< Back", DISP_W - 78, 28, 2);

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
  tft.drawString("Scanning nearby networks...", DISP_W / 2, DISP_H / 2, 4);

  int n = WiFi.scanNetworks();
  tft.fillRect(0, 56, DISP_W, DISP_H - 56, TFT_BLACK);
  if (n <= 0)
  {
    tft.drawString("No Wi-Fi networks found", DISP_W / 2, DISP_H / 2, 4);
    return;
  }
  int shown = (n > 6) ? 6 : n;
  for (int i = 0; i < shown; i++)
  {
    int16_t y = 70 + i * 64;
    tft.fillRoundRect(24, y, DISP_W - 48, 54, 10, 0x18E3);
    tft.drawRoundRect(24, y, DISP_W - 48, 54, 10, 0x39E7);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_WHITE, 0x18E3);
    tft.drawString(WiFi.SSID(i), 44, y + 27, 4);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(TFT_CYAN, 0x18E3);
    tft.drawString(String(WiFi.RSSI(i)) + " dBm", DISP_W - 44, y + 27, 2);
  }

  unsigned long startWait = millis();
  bool wasDown = true;
  uint16_t tx = 0, ty = 0;
  while (millis() - startWait < 30000UL)
  {
    otaServer.handleClient();
    LcarsAudio::update();
    bool down = getTouchPixel(tx, ty);
    if (down && !wasDown && tx >= (DISP_W - 140) && ty <= 56)
    {
      LcarsAudio::beepLow();
      break;
    }
    wasDown = down;
    delay(25);
  }
}
#endif