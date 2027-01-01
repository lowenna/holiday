#include "markets.h"
#include "web_portal.h"
#include "display_config.h"
#include "nvs_config.h"
#include "ota_updater.h"
#include "otawebpage.h"
#include "fw_version.h"
#include "iss.h"
#include "planets.h"
#include "gpiopins.h"
#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <ESPmDNS.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#ifndef BOARD_WAVESHARE_43C
#include <XPT2046_Touchscreen.h>
#endif
#include <nvs.h>
#include <esp_chip_info.h>
#include <esp_ota_ops.h>

extern TFT_eSPI tft;
#ifndef BOARD_WAVESHARE_43C
extern XPT2046_Touchscreen touch;
#endif
extern Preferences prefs;
extern WebServer otaServer;
extern void sendBuiltinBgJpg(WebServer &srv);

extern char gWhere[21], gHomeWhere[21], gHour[3], gMins[3], gDay[3], gMonth[3], gYear[5], gClockHex[8];
extern bool gSoundEnabled, gWeatherEnabled, gDimmerEnabled, gIslandPlusOne, gRainAsPercent, gUsedHttpTimeFallback;
extern bool hasCachedCoords, hasDestUtcOffset, hasMarineData, touchWasDown;
extern float cachedLat, cachedLon;
extern unsigned long lastWeatherFetchMs;
extern uint8_t currentBacklightLevel, gCpu0LoadPct, gCpu1LoadPct;
extern bool inDimClockMode;
extern uint32_t gLoopHz, gMaxLoopMs, gTotalTaps;
extern int16_t gLastTouchX, gLastTouchY, gLastTouchZ;
extern volatile bool gVirtualTapPending;
extern volatile uint16_t gVirtualTapX, gVirtualTapY; extern volatile int gVirtualSwipeSteps, gVirtualSwipeTotal; extern volatile int16_t gVsX1, gVsY1, gVsX2, gVsY2;
extern long getEffectiveDestOffsetSec();

char otaHostname[24];
char gBgSetting[48] = "builtin";
bool gMdnsOk = false;
bool gHasValidFlashBg = false;
static volatile bool gScreenCaptureBusy = false;
static bool gBgUploadOk = false;

// Computes unique mDNS/AP hostname from ESP32 eFuse MAC
void initHostname()
{
  uint16_t shortId = (uint16_t)(ESP.getEfuseMac() >> 32);
  snprintf(otaHostname, sizeof(otaHostname), "countdown-%04x", shortId);
}

// Frees any temporary background JPEG buffer
void freeCustomBgBuffer()
{
}

// Verifies /bg.jpg in LittleFS
bool loadCustomBgFromFlash()
{
  gHasValidFlashBg = false;
  if (!LittleFS.begin(true)) return false;
  if (strcmp(gBgSetting, "builtin") == 0 || !LittleFS.exists("/bg.jpg")) return false;

  File f = LittleFS.open("/bg.jpg", "r");
  if (!f) return false;
  size_t sz = f.size();
  uint8_t hdr[2] = {0, 0};
  size_t n = f.read(hdr, 2);
  f.close();

  if (sz < 512 || sz > MAX_BG_BYTES || n != 2 || hdr[0] != 0xFF || hdr[1] != 0xD8) return false;
  gHasValidFlashBg = true;
  return true;
}

// Downloads a preset JPEG from GitHub into LittleFS /bg.jpg
bool downloadPresetBgToFlash(const String &fileName)
{
  if (WiFi.status() != WL_CONNECTED || fileName.length() == 0) return false;
  String resolved = fileName;
  if (!resolved.endsWith(".jpg") && !resolved.endsWith(".JPG")) {
    resolved += (DISP_W >= 600) ? "_800x480.jpg" : "_320x240.jpg";
  }
  String url = String("https://raw.githubusercontent.com/lowenna/holiday/master/backgrounds/") + resolved;

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
  http.setTimeout(8000);
  if (!http.begin(client, url)) return false;

  if (http.GET() != HTTP_CODE_OK) { http.end(); return false; }
  int len = http.getSize();
  if (len <= 512 || len > ((DISP_W >= 600) ? 262144 : MAX_BG_BYTES) || !LittleFS.begin(true)) { http.end(); return false; }

  File f = LittleFS.open("/bg.jpg", "w");
  if (!f) { http.end(); return false; }

  WiFiClient *stream = http.getStreamPtr();
  uint8_t chunk[512];
  size_t written = 0;
  unsigned long lastMs = millis();
  while (http.connected() && written < (size_t)len)
  {
    size_t avail = stream->available();
    if (avail > 0)
    {
      int n = stream->readBytes(chunk, min(avail, sizeof(chunk)));
      if (n > 0) { f.write(chunk, n); written += n; lastMs = millis(); }
    }
    else if (millis() - lastMs > 8000UL) break;
    else delay(5);
  }
  f.close();
  http.end();
  if (written != (size_t)len) { LittleFS.remove("/bg.jpg"); return false; }
  return true;
}

// Receives multipart JPEG upload and writes to LittleFS /bg.jpg
static void handleBgUpload()
{
  static File bgFile;
  HTTPUpload &up = otaServer.upload();
  if (up.status == UPLOAD_FILE_START)
  {
    gBgUploadOk = false;
    if (LittleFS.begin(true)) { bgFile = LittleFS.open("/bg.jpg", "w"); gBgUploadOk = (bool)bgFile; }
  }
  else if (up.status == UPLOAD_FILE_WRITE && gBgUploadOk && bgFile)
  {
    if (up.totalSize + up.currentSize > MAX_BG_BYTES || bgFile.write(up.buf, up.currentSize) != up.currentSize) gBgUploadOk = false;
  }
  else if (up.status == UPLOAD_FILE_END)
  {
    if (bgFile) bgFile.close();
    if (!gBgUploadOk || up.totalSize < 512 || up.totalSize > MAX_BG_BYTES) { gBgUploadOk = false; LittleFS.remove("/bg.jpg"); }
  }
  else if (up.status == UPLOAD_FILE_ABORTED)
  {
    gBgUploadOk = false;
    if (bgFile) bgFile.close();
    LittleFS.remove("/bg.jpg");
  }
}

// Streams a 320x240 24-bit BMP screenshot of the ILI9341 framebuffer
static void handleScreenBmp()
{
#ifdef BOARD_WAVESHARE_43C
  (void)0;
#endif
  if (gScreenCaptureBusy || otaInProgress) { otaServer.send(503, "text/plain", "Busy"); return; }
  WiFiClient client = otaServer.client();
  if (!client || !client.connected()) return;

  gScreenCaptureBusy = true;
  client.setNoDelay(true);
  const uint32_t w = tft.width(), h = tft.height(), rowBytes = w * 3, imageSize = rowBytes * h, fileSize = 54 + imageSize;
  uint32_t negH = (uint32_t)(-(int32_t)h);
  uint16_t burstRows = 32;
  uint8_t *buf = (uint8_t *)ps_malloc(rowBytes * burstRows);
  if (!buf) { burstRows = 8; buf = (uint8_t *)malloc(rowBytes * burstRows); }
  if (!buf) { gScreenCaptureBusy = false; otaServer.send(503, "text/plain", "Busy"); return; }

  client.print("HTTP/1.1 200 OK\r\nContent-Type: image/bmp\r\nCache-Control: no-store\r\nConnection: close\r\nContent-Length: " + String(fileSize) + "\r\n\r\n");
  uint8_t hdr[54] = {'B','M',(uint8_t)fileSize,(uint8_t)(fileSize>>8),(uint8_t)(fileSize>>16),(uint8_t)(fileSize>>24),0,0,0,0,54,0,0,0,40,0,0,0,(uint8_t)w,(uint8_t)(w>>8),(uint8_t)(w>>16),(uint8_t)(w>>24),(uint8_t)negH,(uint8_t)(negH>>8),(uint8_t)(negH>>16),(uint8_t)(negH>>24),1,0,24,0,0,0,0,0,(uint8_t)imageSize,(uint8_t)(imageSize>>8),(uint8_t)(imageSize>>16),(uint8_t)(imageSize>>24),0x13,0x0B,0,0,0x13,0x0B,0,0,0,0,0,0,0,0,0,0};
  client.write(hdr, sizeof(hdr));

  for (uint16_t y = 0; y < tft.height() && client.connected(); y += burstRows)
  {
    uint16_t rows = min((uint16_t)burstRows, (uint16_t)(tft.height() - y));
    tft.readRectRGB(0, y, tft.width(), rows, buf);
    for (uint32_t i = 0; i < rows * rowBytes; i += 3) { uint8_t t = buf[i]; buf[i] = buf[i + 2]; buf[i + 2] = t; }
    size_t want = rows * rowBytes;
    if (client.write(buf, want) != want) break;
    yield();
  }
  client.flush();
  client.stop();
  free(buf);

  #ifndef BOARD_WAVESHARE_43C
  digitalWrite(TFT_CS, HIGH);
  digitalWrite(AZTOUCH_TOUCH_CS, HIGH);
  SPI.end();
  SPI.begin(TFT_SCLK, TFT_MISO, TFT_MOSI, TFT_CS);
  touch.begin();
  touch.setRotation(1);
#endif
  touchWasDown = false;
  gScreenCaptureBusy = false;
}
// Recursively lists all LittleFS files with size and last-write timestamp for /sysinfo
static void appendFsDirJson(File dir, String &out, bool &first)
{
  if (!dir || !dir.isDirectory()) return;
  File entry = dir.openNextFile();
  while (entry)
  {
    if (entry.isDirectory())
    {
      appendFsDirJson(entry, out, first);
    }
    else
    {
      String name = String(entry.path());
      if (name.length() == 0) name = "/" + String(entry.name());
      name.replace("\"", "\\\"");
      size_t sz = entry.size();
      time_t lw = entry.getLastWrite();
      char tsBuf[24] = "";
      if (lw > 1700000000L)
      {
        struct tm tmW = {};
        localtime_r(&lw, &tmW);
        snprintf(tsBuf, sizeof(tsBuf), "%04d-%02d-%02d %02d:%02d",
                 tmW.tm_year + 1900, tmW.tm_mon + 1, tmW.tm_mday, tmW.tm_hour, tmW.tm_min);
      }
      if (!first) out += ",";
      first = false;
      out += "{\"p\":\"" + name + "\",\"s\":" + String((uint32_t)sz) + ",\"t\":\"" + String(tsBuf) + "\"}";
    }
    entry.close();
    entry = dir.openNextFile();
  }
}

static String buildFsFilesJson()
{
  if (!LittleFS.begin(true)) return "[]";
  File root = LittleFS.open("/");
  if (!root) return "[]";
  String out = "[";
  bool first = true;
  appendFsDirJson(root, out, first);
  root.close();
  return out + "]";
}

// Serializes all NVS entries into a JSON array string for /sysinfo
static String buildNvsJson()
{
  String out = "[";
  bool first = true;
  nvs_iterator_t it = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY);
  while (it != nullptr)
  {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);
    String ns = String(info.namespace_name), key = String(info.key), val = "";
    bool secret = ((ns == "wifi_networks" && key.startsWith("password_")) || (ns == "nvs.net80211" && key.indexOf("pswd") >= 0));
    if (secret) val = "***";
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
            char b[130];
            if (nvs_get_str(h, info.key, b, &len) == ESP_OK) val = "\"" + String(b) + "\"";
          }
          else val = "(str)";
        }
        else if (info.type == NVS_TYPE_U8) { uint8_t v = 0; nvs_get_u8(h, info.key, &v); val = (ns == "holiday" || ns == "display") ? (v ? "true" : "false") : String(v); }
        else if (info.type == NVS_TYPE_I16) { int16_t v = 0; nvs_get_i16(h, info.key, &v); val = String(v); }
        else if (info.type == NVS_TYPE_U16) { uint16_t v = 0; nvs_get_u16(h, info.key, &v); val = String(v); }
        else if (info.type == NVS_TYPE_I32) { int32_t v = 0; nvs_get_i32(h, info.key, &v); val = String(v); }
        else if (info.type == NVS_TYPE_U32) { uint32_t v = 0; nvs_get_u32(h, info.key, &v); val = String(v); }
        else if (info.type == NVS_TYPE_BLOB) {
          size_t l = 0;
          nvs_get_blob(h, info.key, nullptr, &l);
          if (l == sizeof(float) && (key.endsWith("latitude") || key.endsWith("longitude"))) {
            float fv = 0.0f;
            if (nvs_get_blob(h, info.key, &fv, &l) == ESP_OK) val = String(fv, 4);
            else val = "blob(4B)";
          } else {
            val = "blob(" + String(l) + "B)";
          }
        }
        else val = "type " + String((int)info.type);
        nvs_close(h);
      }
    }
    ns.replace("\"", "\\\""); key.replace("\"", "\\\""); val.replace("\"", "\\\"");
    if (!first) out += ",";
    first = false;
    out += "{\"ns\":\"" + ns + "\",\"k\":\"" + key + "\",\"v\":\"" + val + "\"}";
    it = nvs_entry_next(it);
  }
  return out + "]";
}

// Builds and serves the /sysinfo JSON diagnostics payload
static void handleSysInfo()
{
  unsigned long upSec = millis() / 1000UL;
  char upBuf[32];
  snprintf(upBuf, sizeof(upBuf), "%luh %02lum %02lus", upSec / 3600UL, (upSec % 3600UL) / 60UL, upSec % 60UL);

  #ifdef BOARD_WAVESHARE_43C
  const char *boardKey = "waveshare-43c";
  bool isHeadlessS3 = !tft.hasTouchHardware();
#else
  const char *boardKey = "aztouch";
  bool isHeadlessS3 = false;
#endif
  uint32_t heapTot = ESP.getHeapSize(), heapFree = ESP.getFreeHeap();
  uint32_t fsTot = LittleFS.begin(true) ? (uint32_t)LittleFS.totalBytes() : 0;
  uint32_t fsUse = (fsTot > 0) ? (uint32_t)LittleFS.usedBytes() : 0;
  prefs.begin("holiday", true); size_t nvsFree = prefs.freeEntries(); prefs.end();

  int briPct = (int)roundf((currentBacklightLevel / 255.0f) * 100.0f);
  String scrMode = inDimClockMode ? "Dim Clock Only" : ("Active (" + String(briPct) + "%)");
  const esp_partition_t *part = esp_ota_get_running_partition();

  char dBuf[16], tBuf[16], rdBuf[16] = "", rtBuf[16] = "";
  snprintf(dBuf, sizeof(dBuf), "%04d-%02d-%02d", atoi(gYear), atoi(gMonth), atoi(gDay));
  snprintf(tBuf, sizeof(tBuf), "%02d:%02d", atoi(gHour), atoi(gMins));
  if (gHasReturnDate && gRetYear >= 2020)
  {
    snprintf(rdBuf, sizeof(rdBuf), "%04d-%02d-%02d", gRetYear, gRetMonth, gRetDay);
    snprintf(rtBuf, sizeof(rtBuf), "%02d:%02d", gRetHour, gRetMinute);
  }

  esp_chip_info_t ci;
  esp_chip_info(&ci);
  String featStr = String(ci.cores) + "C";
  if (ci.features & CHIP_FEATURE_WIFI_BGN) featStr += "/WiFi";
  if (ci.features & CHIP_FEATURE_BT)       featStr += "/BT";
  if (ci.features & CHIP_FEATURE_BLE)      featStr += "/BLE";
  if (ESP.getPsramSize() > 0)              featStr += "/PSRAM";

#ifdef BOARD_WAVESHARE_43C
  const char *fmStr = "DIO";
#else
  FlashMode_t fm = ESP.getFlashChipMode();
  const char *fmStr = (fm == FM_QIO) ? "QIO" : ((fm == FM_QOUT) ? "QOUT" : ((fm == FM_DIO) ? "DIO" : ((fm == FM_DOUT) ? "DOUT" : "OPI")));
#endif

  String touchStr = (gLastTouchX >= 0) ? (String(gLastTouchX) + ", " + String(gLastTouchY) + ", " + String(gLastTouchZ)) : "None";
  String coordStr = hasCachedCoords ? (String(cachedLat, 4) + ", " + String(cachedLon, 4)) : "Not resolved";

  String tzStr = "Pending";
  if (hasDestUtcOffset) {
    long effSec = getEffectiveDestOffsetSec();
    float hrs = effSec / 3600.0f;
    tzStr = String("UTC") + (hrs >= 0 ? "+" : "") + String(hrs, (effSec % 3600 == 0) ? 0 : 1);
    if (gIslandPlusOne) tzStr += " (+1h)";
  }

  String wxAgeStr = "Disabled";
  if (gWeatherEnabled) {
    if (lastWeatherFetchMs == 0) wxAgeStr = "Pending";
    else {
      unsigned long ageSec = (millis() - lastWeatherFetchMs) / 1000UL;
      wxAgeStr = (ageSec < 60) ? (String(ageSec) + "s ago") : (String(ageSec / 60UL) + "m ago");
    }
  }

  String j; j.reserve(2200);
  j = "{\"board\":\"" + String(boardKey) + "\",\"headless\":" + String(isHeadlessS3 ? "true" : "false") +
      ",\"cpu0\":" + String(gCpu0LoadPct) + ",\"cpu1\":" + String(gCpu1LoadPct) +
      ",\"loopHz\":" + String(gLoopHz) + ",\"maxLoopMs\":" + String(gMaxLoopMs) +
      ",\"screenMode\":\"" + scrMode + "\",\"lastTouch\":\"" + touchStr + "\",\"taps\":" + String(gTotalTaps) +
      ",\"fw\":\"" + String(FW_VERSION) + "\",\"sdk\":\"" + String(ESP.getSdkVersion()) +
      "\",\"hostname\":\"" + String(otaHostname) + ".local\",\"uptime\":\"" + String(upBuf) +
      "\",\"chipModel\":\"" + String(ESP.getChipModel()) + "\",\"features\":\"" + featStr +
      "\",\"cpuMhz\":" + String(ESP.getCpuFreqMHz()) +
      ",\"xtalMhz\":" + String(getXtalFrequencyMhz()) + ",\"chipTemp\":" + String(temperatureRead(), 1) +
      ",\"otaPart\":\"" + String(part ? part->label : "unknown") +
      "\",\"heapTotal\":" + String(heapTot) + ",\"heapUsed\":" + String(heapTot - heapFree) +
      ",\"heapFree\":" + String(heapFree) + ",\"heapMinFree\":" + String(ESP.getMinFreeHeap()) +
      ",\"heapMaxAlloc\":" + String(ESP.getMaxAllocHeap()) +
      ",\"psramTotal\":" + String(ESP.getPsramSize()) + ",\"psramFree\":" + String(ESP.getFreePsram()) +
      ",\"flashSize\":" + String(ESP.getFlashChipSize()) +
      ",\"flashMhz\":" + String(ESP.getFlashChipSpeed() / 1000000UL) + ",\"flashMode\":\"" + String(fmStr) +
      "\",\"sketchSize\":" + String(ESP.getSketchSize()) +
      ",\"freeSketch\":" + String(ESP.getFreeSketchSpace()) + ",\"fsTotal\":" + String(fsTot) +
      ",\"fsUsed\":" + String(fsUse) + ",\"nvsFree\":" + String(nvsFree) +
      ",\"ssid\":\"" + WiFi.SSID() + "\",\"rssi\":" + String(WiFi.RSSI()) +
      ",\"channel\":" + String(WiFi.channel()) + ",\"ip\":\"" + WiFi.localIP().toString() +
      "\",\"gateway\":\"" + WiFi.gatewayIP().toString() + "\",\"dns\":\"" + WiFi.dnsIP().toString() +
      "\",\"mac\":\"" + WiFi.macAddress() + "\",\"resetReason\":" + String((int)esp_reset_reason()) +
      ",\"timeSync\":\"" + String(gUsedHttpTimeFallback ? "HTTPS Date" : "UDP NTP") +
      "\",\"coords\":\"" + coordStr + "\",\"destTz\":\"" + tzStr + "\",\"wxAge\":\"" + wxAgeStr +
      "\",\"homewhere\":\"" + String(gHomeWhere) + "\",\"where\":\"" + String(gWhere) +
      "\",\"date\":\"" + String(dBuf) + "\",\"time\":\"" + String(tBuf) + "\",\"ret_date\":\"" + String(rdBuf) + "\",\"ret_time\":\"" + String(rtBuf) +
      "\",\"bg\":\"" + String(gBgSetting) + "\",\"clkcol\":\"" + String(gClockHex) +
      "\",\"isl1h\":" + String(gIslandPlusOne ? "true" : "false") +
      ",\"dispW\":" + String(tft.width()) + ",\"dispH\":" + String(tft.height()) + ",\"marine\":" + String(hasMarineData ? "true" : "false") +
      ",\"fsFiles\":" + buildFsFilesJson() +
      ",\"nvsEntries\":" + buildNvsJson() + "}";
  otaServer.send(200, "application/json", j);
}

// Handles POST /save from the Settings web form
static void handleSaveSettings()
{
  String prevHomeWhere = String(gHomeWhere);
  String homeWhere = otaServer.arg("homewhere"); homeWhere.trim();
  if (homeWhere.length() > 0) strlcpy(gHomeWhere, homeWhere.c_str(), sizeof(gHomeWhere));

  String where = otaServer.arg("where"), dateStr = otaServer.arg("date"), timeStr = otaServer.arg("time");
  if (dateStr.length() < 10 || timeStr.length() < 5) { otaServer.send(400, "text/plain", "Invalid date/time"); return; }

  String yr = dateStr.substring(0, 4), mo = dateStr.substring(5, 7), dy = dateStr.substring(8, 10);
  String hr = timeStr.substring(0, 2), mn = timeStr.substring(3, 5);
  if (!isValidDateTime(hr.toInt(), mn.toInt(), dy.toInt(), mo.toInt(), yr.toInt())) { otaServer.send(400, "text/plain", "Out of range"); return; }

  gIslandPlusOne = otaServer.hasArg("isl1h");
    if (otaServer.hasArg("ret_date")) {
      String rd = otaServer.arg("ret_date"), rt = otaServer.arg("ret_time");
      rd.trim(); rt.trim();
      if (rd.length() >= 10) {
        int ry = rd.substring(0, 4).toInt();
        int rmo = rd.substring(5, 7).toInt();
        int rdy = rd.substring(8, 10).toInt();
        int rhr = (rt.length() >= 2) ? rt.substring(0, 2).toInt() : 0;
        int rmn = (rt.length() >= 5) ? rt.substring(3, 5).toInt() : 0;
        if (isValidDateTime(rhr, rmn, rdy, rmo, ry)) {
          gRetYear = ry; gRetMonth = rmo; gRetDay = rdy; gRetHour = rhr; gRetMinute = rmn;
          gHasReturnDate = true;
        } else {
          gHasReturnDate = false;
        }
      } else {
        gHasReturnDate = false;
      }
      saveReturnDateSettings();
    }
  String bg = otaServer.arg("bg"); bg.trim();
  strlcpy(gBgSetting, bg.length() > 0 ? bg.c_str() : "builtin", sizeof(gBgSetting));
  String col = otaServer.arg("clkcol"); col.trim();
  setClockColorFromHex(col.length() > 0 ? col : "#06143a");

  prefs.begin("location", false); prefs.putString("home_city", String(gHomeWhere)); prefs.end();
  prefs.begin("display", false); prefs.putString("bg_file", String(gBgSetting)); prefs.putString("clk_col", String(gClockHex)); prefs.end();

  if (strcmp(gBgSetting, "builtin") == 0) { gHasValidFlashBg = false; if (LittleFS.begin(true) && LittleFS.exists("/bg.jpg")) LittleFS.remove("/bg.jpg"); }
  else if (strcmp(gBgSetting, "custom") == 0) loadCustomBgFromFlash();
  else if (downloadPresetBgToFlash(String(gBgSetting))) loadCustomBgFromFlash();
  else {
    strlcpy(gBgSetting, "builtin", sizeof(gBgSetting));
    gHasValidFlashBg = false;
    prefs.begin("display", false); prefs.putString("bg_file", "builtin"); prefs.end();
  }

  bool homeChanged = (homeWhere.length() > 0 && !homeWhere.equalsIgnoreCase(prevHomeWhere));
  writePreferences(hr, mn, dy, mo, yr, where);
  extern bool hasHomeCoords;
  if (homeChanged)
  {
    hasHomeCoords = false; hasHomeUtcOffset = false; gHomeUtcOffsetSec = 0;
    prefs.begin("geocode", false); prefs.remove("home_utc_off"); prefs.remove("home_name"); prefs.end();
    lastWeatherFetchMs = 0;
  }
  otaServer.send(200, "text/plain", "OK");
}

// Registers all HTTP endpoints and starts the port 80 WebServer
bool setupOTA()
{
  LittleFS.begin(true);
  bool mdnsOk = MDNS.begin(otaHostname);
  if (mdnsOk) MDNS.addService("http", "tcp", 80);
  const char *hdrs[] = {"Content-Length"};
  otaServer.collectHeaders(hdrs, 1);

    otaServer.on("/topmenu", HTTP_ANY, [](){ Serial.println("[PORTAL] /topmenu");
#ifdef BOARD_WAVESHARE_43C
    extern bool gWsTopMenuOpen; gWsTopMenuOpen = !gWsTopMenuOpen;
#endif
    otaServer.send(200, "text/plain", "OK"); });
  otaServer.on("/bottomdock", HTTP_ANY, [](){ Serial.println("[PORTAL] /bottomdock");
#ifdef BOARD_WAVESHARE_43C
    extern void wakeWaveshareDock(); wakeWaveshareDock();
#endif
    otaServer.send(200, "text/plain", "OK"); });
otaServer.on("/", HTTP_GET, []() { otaServer.sendHeader("Cache-Control", "no-store, no-cache, must-revalidate"); otaServer.send_P(200, "text/html", OTA_PAGE_HTML); });
  otaServer.on("/screen.bmp", HTTP_GET, handleScreenBmp);
otaServer.on("/sysinfo", HTTP_GET, handleSysInfo);
  otaServer.on("/save", HTTP_POST, handleSaveSettings);
  otaServer.on("/uploadbg", HTTP_POST, []() { otaServer.send(gBgUploadOk ? 200 : 400, "text/plain", gBgUploadOk ? "OK" : "Invalid image"); }, handleBgUpload);

  otaServer.on("/tap", HTTP_ANY, []() {
  if (otaServer.hasArg("x1") && otaServer.hasArg("y1") && otaServer.hasArg("x2") && otaServer.hasArg("y2")) {
      int x1 = otaServer.arg("x1").toInt(), y1 = otaServer.arg("y1").toInt(), x2 = otaServer.arg("x2").toInt(), y2 = otaServer.arg("y2").toInt();
      Serial.printf("[PORTAL-SWIPE] (%d,%d)->(%d,%d)\n", x1, y1, x2, y2);
      gVsX1 = x1; gVsY1 = y1; gVsX2 = x2; gVsY2 = y2; gVirtualSwipeTotal = 6; gVirtualSwipeSteps = 6;
      otaServer.send(200, "text/plain", "OK");
      return;
    }
    if (!otaServer.hasArg("x") || !otaServer.hasArg("y")) { otaServer.send(400, "text/plain", "Missing x/y"); return; }
    gVirtualTapX = (uint16_t)constrain(otaServer.arg("x").toInt(), 0L, (long)(tft.width() - 1));
    gVirtualTapY = (uint16_t)constrain(otaServer.arg("y").toInt(), 0L, (long)(tft.height() - 1));
    gVirtualTapPending = true;
#ifdef BOARD_WAVESHARE_43C
    Serial.printf("[S3-DIAG] /tap x=%u y=%u\n", (unsigned)gVirtualTapX, (unsigned)gVirtualTapY);
#endif
    otaServer.send(200, "text/plain", "OK");
  });

  otaServer.on("/bg.jpg", HTTP_GET, []() {
    bool builtin = otaServer.hasArg("builtin") && otaServer.arg("builtin") == "1";
    if (!builtin && strcmp(gBgSetting, "builtin") != 0 && LittleFS.begin(true) && LittleFS.exists("/bg.jpg"))
    {
      File f = LittleFS.open("/bg.jpg", "r");
      if (f) { otaServer.streamFile(f, "image/jpeg"); f.close(); return; }
    }
    sendBuiltinBgJpg(otaServer);
  });

  otaServer.on("/checkota", HTTP_GET, []() {
    String json = fetchRemoteVersionJson();
    if (json.length() > 0) otaServer.send(200, "application/json", json);
    else otaServer.send(502, "text/plain", "GitHub unreachable");
  });

  otaServer.on("/cloudota", HTTP_POST, []() {
    if (otaServer.hasArg("url")) { pendingCloudOtaUrl = otaServer.arg("url"); otaServer.send(200, "text/plain", "OK"); }
    else otaServer.send(400, "text/plain", "Missing url");
  });

  otaServer.on("/resetnvs", HTTP_POST, []() {
    String ns = otaServer.arg("ns"); ns.trim();
    clearUserNvsNamespace(ns);
    otaServer.send(200, "text/plain", "Cleared");
    delay(500); ESP.restart();
  });

  otaServer.on("/resetall", HTTP_POST, []() {
    clearAllUserNvs();
    otaServer.send(200, "text/plain", "Cleared all");
    delay(500); ESP.restart();
  });

  otaServer.on("/reboot", HTTP_POST, []() {
    otaServer.send(200, "text/plain", "Rebooting");
    delay(500); ESP.restart();
  });

  otaServer.on("/update", HTTP_POST, []() {
    bool ok = !Update.hasError() && otaInProgress;
    otaServer.sendHeader("Connection", "close");
    otaServer.send(200, "text/plain", ok ? "OK" : "FAIL");
    delay(1000);
    if (ok) ESP.restart();
  }, handleOTAUpload);

#ifdef BOARD_WAVESHARE_43C
  otaServer.on("/marketsjson", HTTP_GET, []() {
    otaServer.send(200, "application/json", getMarketsConfigJson());
  });
  otaServer.on("/savemarkets", HTTP_POST, []() {
    String t = otaServer.hasArg("tickers") ? otaServer.arg("tickers") : "";
    bool fx = otaServer.hasArg("show_fx") && (otaServer.arg("show_fx") == "1");
    saveMarketsConfig(t, fx);
    otaServer.send(200, "text/plain", "OK");
  });
#endif
  otaServer.begin();
  return mdnsOk;
}


