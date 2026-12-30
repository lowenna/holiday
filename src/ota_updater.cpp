#include "ota_updater.h"
#include "display_config.h"
#include "touch_backlight.h"
#include "ui_widgets.h"
#include "fw_version.h"
#include "gpiopins.h"
extern void playBeep(uint16_t freq, uint16_t durMs);
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Update.h>
#include <ESPmDNS.h>
#include "esp_heap_caps.h"
#include "esp_bt.h"
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <array>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;
extern void freeCustomBgBuffer();
extern bool loadCustomBgFromFlash();
extern void initSprites();

#ifdef BOARD_WAVESHARE_43C
static constexpr const char *BOARD_OTA_KEY = "waveshare-43c";
static constexpr uint16_t EXPECTED_CHIP_ID = 0x0009; // ESP32-S3
#else
static constexpr const char *BOARD_OTA_KEY = "aztouch";
static constexpr uint16_t EXPECTED_CHIP_ID = 0x0000; // ESP32
#endif

static bool isValidChipFirmwareHeader(const uint8_t *buf, size_t len)
{
  if (!buf || len < 14) return false;
  if (buf[0] != 0xE9) return false;
  uint16_t chipId = (uint16_t)buf[12] | ((uint16_t)buf[13] << 8);
  return (chipId == EXPECTED_CHIP_ID);
}
bool otaInProgress = false;
String pendingCloudOtaUrl = "";

static const char *VERSION_JSON_URL =
    "https://raw.githubusercontent.com/lowenna/holiday/refs/heads/master/firmware/version.json";

// Extracts a string field value by key from a JSON response
static String extractJsonString(const String &json, const String &key)
{
  String token = String('"') + key + String('"');
  int kPos = json.indexOf(token);
  if (kPos < 0)
    return "";
  int colonPos = json.indexOf(':', kPos + token.length());
  if (colonPos < 0)
    return "";
  int q1 = json.indexOf('"', colonPos + 1);
  if (q1 < 0)
    return "";
  int q2 = json.indexOf('"', q1 + 1);
  if (q2 < 0)
    return "";
  return json.substring(q1 + 1, q2);
}

// Renders the firmware update progress bar screen
void drawOtaProgressScreen(const char *statusText, int percent)
{
  static String lastStatus = "";
  const bool big = (DISP_W >= 600);
  const int16_t cx = DISP_W / 2;
  const int16_t cardW = big ? 560 : 300;
  const int16_t cardX = (DISP_W - cardW) / 2;
  const int16_t cardY = big ? 76 : 40;
  const int16_t cardH = big ? 280 : 146;
  const int16_t barW = big ? 480 : 264;
  const int16_t barH = big ? 32 : 22;
  const int16_t barX = (DISP_W - barW) / 2;
  const int16_t barY = big ? 190 : 96;

  if (!otaInProgress)
  {
    otaInProgress = true;
    lastStatus = "";
    drawModernHeader("Firmware Update");

    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, UI_CARD);
    tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, UI_ACCENT_DK);

    tft.fillRoundRect(barX, barY, barW, barH, 6, UI_CARD_ALT);
    tft.drawRoundRect(barX, barY, barW, barH, 6, UI_BORDER);

    tft.drawFastHLine(cardX, DISP_H - (big ? 86 : 46), cardW, UI_BORDER);
    tft.setFreeFont(nullptr);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(UI_TEXT_MUTED, UI_BG);
    tft.drawString("Do not power off device", cx, DISP_H - (big ? 46 : 26), big ? 4 : 2);
  }

  tft.setFreeFont(nullptr);
  tft.setTextDatum(MC_DATUM);

  String curStatus = String(statusText);
  if (curStatus != lastStatus)
  {
    lastStatus = curStatus;
    tft.setTextPadding(cardW - 20);
    tft.setTextColor(UI_ACCENT, UI_CARD);
    tft.drawString(curStatus, cx, big ? 130 : 66, big ? 4 : 2);
    tft.setTextPadding(0);
  }

  int clampedPct = constrain(percent, 0, 100);
  int fillW = map(clampedPct, 0, 100, 0, barW - 4);
  if (fillW > 4)
  {
    tft.fillRoundRect(barX + 2, barY + 2, fillW, barH - 4, 4, UI_SUCCESS);
  }

  String pctStr = String(clampedPct) + "%";
  tft.setTextPadding(140);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString(pctStr, cx, big ? 286 : 148, 4);
  tft.setTextPadding(0);
  tft.setTextDatum(TL_DATUM);
}

// Handles multipart HTTP firmware binary upload (/update)
void handleOTAUpload()
{
  static size_t otaExpectedSize = 0;
  static int lastOtaPct = -1;

  HTTPUpload &upload = otaServer.upload();
  if (upload.status == UPLOAD_FILE_START)
  {
    Serial.printf("OTA Update Start: %s\n", upload.filename.c_str());
    otaInProgress = false;
    lastOtaPct = -1;

    if (otaServer.hasArg("size"))
      otaExpectedSize = (size_t)otaServer.arg("size").toInt();
    else if (otaServer.hasHeader("Content-Length"))
      otaExpectedSize = (size_t)otaServer.header("Content-Length").toInt();
    else
      otaExpectedSize = 0;

    topTimeSprite.deleteSprite();
    countdownFgSprite.deleteSprite();
    freeCustomBgBuffer();

    drawOtaProgressScreen("Uploading firmware...", 0);
    if (!Update.begin(otaExpectedSize > 0 ? otaExpectedSize : UPDATE_SIZE_UNKNOWN))
    {
      Update.printError(Serial);
      otaInProgress = false;
      loadCustomBgFromFlash();
      initSprites();
    }
  }
  else if (upload.status == UPLOAD_FILE_WRITE)
  {
    if (upload.totalSize == 0 && !isValidChipFirmwareHeader(upload.buf, upload.currentSize))
    {
      Update.abort();
      otaInProgress = false;
      loadCustomBgFromFlash();
      initSprites();
      showScreenError("WRONG BOARD BIN", "Firmware is for a different ESP32 chip!", true, 3000);
      return;
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize)
    {
      Update.printError(Serial);
    }
    else if (otaExpectedSize > 0)
    {
      int pct = (int)min(99UL, (unsigned long)((upload.totalSize * 100UL) / otaExpectedSize));
      if (pct != lastOtaPct && (pct % 4 == 0 || pct >= 98))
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
      loadCustomBgFromFlash();
      initSprites();
      showScreenError("OTA FAILED", "Firmware flash failed!", true, 3000);
    }
  }
  else if (upload.status == UPLOAD_FILE_ABORTED)
  {
    Update.abort();
    otaInProgress = false;
    loadCustomBgFromFlash();
    initSprites();
    Serial.println("OTA Update Aborted");
  }
}

// Downloads and flashes a firmware binary from GitHub over TLS
static void performCloudOTA(const String &binUrl)
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();
  freeCustomBgBuffer();
  otaServer.stop();
  MDNS.end();
  WiFi.setSleep(false);
  WiFi.scanDelete();

  otaInProgress = false;
  drawOtaProgressScreen("Connecting to GitHub...", 0);

  // Pre-allocate the 4096-byte flash write buffer BEFORE mbedTLS fragments heap,
  // then release it right before Update.begin() so Updater::begin() is guaranteed a 4KB block.
#if !defined(BOARD_WAVESHARE_43C)
  esp_bt_controller_mem_release(ESP_BT_MODE_BTDM);
#endif
  Serial.printf("[OTA] Cloud OTA heap=%u, max8bit=%u\n",
                ESP.getFreeHeap(),
                heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setConnectTimeout(10000);
  http.setTimeout(20000);

  String fullBinUrl = binUrl;
  fullBinUrl += (fullBinUrl.indexOf('?') >= 0 ? "&t=" : "?t=") + String(esp_random());
  if (!http.begin(client, fullBinUrl))
  {
    otaInProgress = false;
    otaServer.begin();
    loadCustomBgFromFlash();
    initSprites();
    showScreenError("UPDATE ERROR", "Could not connect to server.", true, 3000);
    return;
  }

  int httpCode = http.GET();
  if (httpCode != HTTP_CODE_OK)
  {
    http.end();
    otaInProgress = false;
    otaServer.begin();
    loadCustomBgFromFlash();
    initSprites();
    String err = "Download failed (HTTP " + String(httpCode) + ")";
    showScreenError("UPDATE ERROR", err.c_str(), true, 3000);
    return;
  }

  int totalLen = http.getSize();
  Serial.printf("[OTA] totalLen=%d, freeSketch=%u, freeHeap=%u, max8bit=%u\n",
                totalLen, ESP.getFreeSketchSpace(), ESP.getFreeHeap(),
                heap_caps_get_largest_free_block(MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL));
  size_t bSz = (totalLen > 0) ? (size_t)totalLen : UPDATE_SIZE_UNKNOWN; if (!Update.begin(bSz))
  {
    http.end();
    otaInProgress = false;
    otaServer.begin();
    loadCustomBgFromFlash();
    initSprites();
    showScreenError("UPDATE ERROR", ("OTA err " + String(Update.getError()) + " sz=" + String(totalLen) + " max=" + String(ESP.getMaxAllocHeap())).c_str(), true, 3000);
    return;
  }

  const size_t bufCap = 512;
  std::vector<uint8_t> buf(bufCap);
  if (buf.empty())
  {
    Update.abort();
    http.end();
    otaInProgress = false;
    otaServer.begin();
    loadCustomBgFromFlash();
    initSprites();
    showScreenError("UPDATE ERROR", "Out of stream buffer RAM.", true, 3000);
    return;
  }

  WiFiClient *stream = http.getStreamPtr();
  size_t written = 0;
  int lastPct = -1;

  stream->setTimeout(15000);
  unsigned long lastRxMs = millis();
  while (totalLen <= 0 || written < (size_t)totalLen)
  {
    int r = stream->read(buf.data(), bufCap);
    if (r > 0)
    {
      lastRxMs = millis();
      static uint8_t hdrBuf[24];
      static size_t hdrGot = 0;
      if (written == 0) hdrGot = 0;
      if (hdrGot < sizeof(hdrBuf))
      {
        size_t cp = sizeof(hdrBuf) - hdrGot;
        if ((size_t)r < cp) cp = (size_t)r;
        memcpy(hdrBuf + hdrGot, buf.data(), cp);
        hdrGot += cp;
        if (hdrGot == sizeof(hdrBuf) && !isValidChipFirmwareHeader(hdrBuf, sizeof(hdrBuf)))
        {
          Serial.printf("[OTA] Bad header bytes: %02X %02X ... chip=%02X%02X\n", hdrBuf[0], hdrBuf[1], hdrBuf[13], hdrBuf[12]);
          Update.abort();
          http.end();
          otaInProgress = false;
          otaServer.begin();
          loadCustomBgFromFlash();
          initSprites();
          showScreenError("OTA FAILED", "Rejected cloud binary: wrong ESP32 chip_id", true, 3000);
          return;
        }
      }
      if (Update.write(buf.data(), (size_t)r) != (size_t)r)
      {
        Update.abort();
        http.end();
        otaInProgress = false;
        otaServer.begin();
        loadCustomBgFromFlash();
        initSprites();
        showScreenError("OTA FAILED", "Flash write error during download.", true, 3000);
        return;
      }
      written += (size_t)r;
      if (totalLen > 0)
      {
        int pct = (int)((written * 100ULL) / (size_t)totalLen);
        if (pct != lastPct && (pct % 2 == 0 || pct == 100))
        {
          lastPct = pct;
          drawOtaProgressScreen("Downloading firmware...", pct);
        }
      }
    }
    else
    {
      if (!client.connected() && !stream->available()) break;
      if (millis() - lastRxMs > 20000UL) break;
      delay(5);
    }
  }

  http.end();

  if (((totalLen > 0) ? (written == (size_t)totalLen) : (written > 100000)) && Update.end(true))
  {
    drawOtaProgressScreen("Complete! Rebooting...", 100);
    delay(1200);
    ESP.restart();
  }
  else
  {
    Update.abort();
    otaInProgress = false;
    otaServer.begin();
    loadCustomBgFromFlash();
    initSprites();
    Serial.printf("[OTA] Incomplete: written=%u / totalLen=%d, connected=%d\n", (unsigned)written, totalLen, (int)client.connected());
    showScreenError("OTA FAILED", "Firmware download incomplete.", true, 3000);
  }
}

// Fetches version.json safely over a direct WiFiClientSecure HTTP/1.0 socket (avoids HTTPClient null-deref on S3)
static String fetchVersionJsonSafe()
{
  if (WiFi.status() != WL_CONNECTED)
    return "";

  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(5000);

  if (!client.connect("raw.githubusercontent.com", 443))
  {
    Serial.println("[OTA] GitHub TLS connect failed");
    return "";
  }

  String req = String("GET /lowenna/holiday/refs/heads/master/firmware/version.json?t=") + String(esp_random()) +
               " HTTP/1.0\r\n"
               "Host: raw.githubusercontent.com\r\n"
               "User-Agent: ESP32-OTA\r\n"
               "Accept: application/json\r\n"
               "Connection: close\r\n\r\n";
  client.print(req);

  unsigned long startMs = millis();
  while (client.connected() && !client.available())
  {
    if (millis() - startMs > 5000UL)
    {
      client.stop();
      return "";
    }
    delay(10);
  }

  String statusLine = client.readStringUntil('\n');
  if (statusLine.indexOf("200") < 0)
  {
    client.stop();
    return "";
  }

  while (client.available())
  {
    String line = client.readStringUntil('\n');
    if (line == "\r" || line.length() == 0)
      break;
  }

  String payload = client.readString();
  client.stop();
  return payload;
}

// Checks GitHub version.json on boot and prompts user to install if newer
void checkAndPromptFirmwareUpdate()
{
  if (WiFi.status() != WL_CONNECTED)
    return;

  Serial.printf("[OTA] Current version: %s. Checking for updates...\n", FW_VERSION);

  String payload = fetchVersionJsonSafe();
  if (payload.length() == 0)
    return;

  String remoteVer = extractJsonString(payload, "version");
  int uIdx = payload.indexOf("\"urls\""); String urlScope = (uIdx >= 0) ? payload.substring(uIdx) : payload; String binUrl = extractJsonString(urlScope, BOARD_OTA_KEY);
#ifndef BOARD_WAVESHARE_43C
  if (binUrl.length() == 0) binUrl = extractJsonString(payload, "url");
  Serial.printf("[OTA] version.json -> installed='%s', url='%s'\n", FW_VERSION, binUrl.c_str());
#endif

  String cleanRemote = remoteVer;
  if (cleanRemote.startsWith("v") || cleanRemote.startsWith("V")) cleanRemote.remove(0, 1);
  String cleanLocal = String(FW_VERSION);
  if (cleanLocal.startsWith("v") || cleanLocal.startsWith("V")) cleanLocal.remove(0, 1);
  if (cleanRemote.length() == 0 || binUrl.length() == 0 || cleanRemote <= cleanLocal)
    return;
  remoteVer = cleanRemote;

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t cardX = big ? 40 : 10, cardY = big ? 76 : 38;
  const int16_t cardW = DISP_W - (cardX * 2), cardH = big ? 280 : 142;
  const int16_t cx = DISP_W / 2;
  const int16_t footY = DISP_H - (big ? 74 : 51);
  const int16_t btnH = big ? 52 : 34;
  const int16_t btnY = footY + (big ? 12 : 8);
  const int16_t gap = big ? 20 : 12;
  const int16_t btnW = (cardW - gap) / 2;
  const int16_t skipX = cardX, instX = cardX + btnW + gap;

  drawModernHeader("Firmware Update");
  tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, UI_CARD);
  tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, UI_ACCENT_DK);

  tft.setFreeFont(nullptr);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_ACCENT, UI_CARD);
  tft.drawString("A newer version is available!", cx, cardY + (big ? 34 : 20), fnt);
  tft.drawFastHLine(cardX + 16, cardY + (big ? 68 : 38), cardW - 32, UI_BORDER);

  int16_t lblX = cardX + (big ? 40 : 18), valX = cardX + (big ? 190 : 108);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString("Installed:", lblX, cardY + (big ? 92 : 52), fnt);
  tft.setTextColor(TFT_WHITE, UI_CARD);
  tft.drawString("v" + String(FW_VERSION), valX, cardY + (big ? 92 : 52), fnt);

  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString("Available:", lblX, cardY + (big ? 144 : 80), fnt);
  tft.setTextColor(UI_SUCCESS, UI_CARD);
  tft.drawString("v" + remoteVer, valX, cardY + (big ? 144 : 80), fnt);

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString("Install now over Wi-Fi?", cx, cardY + (big ? 220 : 116), fnt);
  tft.setTextDatum(TL_DATUM);

  tft.drawFastHLine(cardX, footY, cardW, UI_BORDER);

  drawModernButton(skipX, btnY, btnW, btnH, "Skip (15s)", UI_CARD, UI_BORDER, UI_TEXT_MUTED);
  drawModernButton(instX, btnY, btnW, btnH, "Install Now", UI_SUCCESS_DK, UI_SUCCESS, TFT_WHITE);

  unsigned long promptStart = millis();
  int lastSec = -1;
  bool wasTouching = true;
  uint16_t tx, ty;

  while (millis() - promptStart < 15000UL)
  {
    int secsLeft = max(1, 15 - (int)((millis() - promptStart) / 1000));
    if (secsLeft != lastSec)
    {
      lastSec = secsLeft;
      drawModernButton(skipX, btnY, btnW, btnH, "Skip (" + String(secsLeft) + "s)", UI_CARD, UI_BORDER, UI_TEXT_MUTED);
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= skipX && tx <= (skipX + btnW) && ty >= btnY && ty <= (btnY + btnH))
      {
        playBeep(880, 60);
        break;
      }
      if (tx >= instX && tx <= (instX + btnW) && ty >= btnY && ty <= (btnY + btnH))
      {
        playBeep(880, 60);
        performCloudOTA(binUrl);
        break;
      }
    }
    wasTouching = touching;
    delay(25);
  }

  tft.fillScreen(UI_BG);
}

// Triggers a cloud OTA download and flash from a web portal URL
void triggerCloudOTAFromWeb(const String &binUrl)
{
  if (binUrl.length() > 0)
    performCloudOTA(binUrl);
}

// Fetches raw version.json from GitHub for the web UI
String fetchRemoteVersionJson()
{
  return fetchVersionJsonSafe();
}
