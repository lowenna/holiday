#include "iss.h"
#include "audio.h"
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <time.h>
#include <math.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern char gWhere[];
extern float cachedLat;
extern float cachedLon;
extern bool hasCachedCoords;

extern void drawModernHeader(const char *title, const char *badgeText = nullptr);
extern void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE);
extern bool getTouchPixel(uint16_t &x, uint16_t &y);

bool triggerOpenIssFromWeb = false;

static constexpr uint16_t ISS_BG         = 0x0000;
static constexpr uint16_t ISS_CARD       = 0x18E3;
static constexpr uint16_t ISS_CARD_ALT   = 0x10A2;
static constexpr uint16_t ISS_BORDER     = 0x39E7;
static constexpr uint16_t ISS_ACCENT     = 0x067F;
static constexpr uint16_t ISS_ACCENT_DK  = 0x02B0;
static constexpr uint16_t ISS_SUCCESS    = 0x07E8;
static constexpr uint16_t ISS_TEXT_MUTED = 0x9CD3;

// Home coordinates (SE25 / Croydon, London, UK)
static constexpr float HOME_LAT = 51.3983f;
static constexpr float HOME_LON = -0.0756f;

struct IssTelemetry
{
  float lat = 0.0f;
  float lon = 0.0f;
  float altKm = 0.0f;
  float velKmh = 0.0f;
  String visibility = "unknown";
  String overRegion = "Scanning...";
  bool valid = false;
};

static IssTelemetry gIss;
static constexpr int TRAIL_MAX = 18;
static float trailLat[TRAIL_MAX];
static float trailLon[TRAIL_MAX];
static int trailCount = 0;

static String parseJsonStr(const String &json, const String &key)
{
  String token = String('"') + key + String("\":");
  int pos = json.indexOf(token);
  if (pos < 0)
    return "";
  int q1 = json.indexOf('"', pos + token.length());
  if (q1 < 0)
    return "";
  int q2 = json.indexOf('"', q1 + 1);
  if (q2 < 0)
    return "";
  return json.substring(q1 + 1, q2);
}

static float calcDistanceKm(float lat1, float lon1, float lat2, float lon2)
{
  constexpr float R = 6371.0f;
  float dLat = (lat2 - lat1) * 0.01745329f;
  float dLon = (lon2 - lon1) * 0.01745329f;
  float a = sinf(dLat * 0.5f) * sinf(dLat * 0.5f) +
            cosf(lat1 * 0.01745329f) * cosf(lat2 * 0.01745329f) *
            sinf(dLon * 0.5f) * sinf(dLon * 0.5f);
  float c = 2.0f * atan2f(sqrtf(a), sqrtf(1.0f - a));
  return R * c;
}

static void calcAzimuthElevation(float obsLatDeg, float obsLonDeg,
                                 float issLatDeg, float issLonDeg, float issAltKm,
                                 float &outAzDeg, float &outElDeg, String &outCompass)
{
  constexpr float R_EARTH = 6371.0f;
  constexpr float DEG2RAD = 0.01745329f;
  constexpr float RAD2DEG = 57.29578f;

  float lat1 = obsLatDeg * DEG2RAD;
  float lat2 = issLatDeg * DEG2RAD;
  float dLon = (issLonDeg - obsLonDeg) * DEG2RAD;

  float y = sinf(dLon) * cosf(lat2);
  float x = cosf(lat1) * sinf(lat2) - sinf(lat1) * cosf(lat2) * cosf(dLon);
  float az = atan2f(y, x) * RAD2DEG;
  if (az < 0.0f)
    az += 360.0f;
  outAzDeg = az;

  const char *dirs[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                        "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  int idx = (int)roundf(az / 22.5f) % 16;
  outCompass = String(dirs[idx]);

  float cosPsi = sinf(lat1) * sinf(lat2) + cosf(lat1) * cosf(lat2) * cosf(dLon);
  cosPsi = constrain(cosPsi, -1.0f, 1.0f);
  float sinPsi = sqrtf(max(0.0f, 1.0f - cosPsi * cosPsi));

  float rIss = R_EARTH + issAltKm;
  outElDeg = atan2f(rIss * cosPsi - R_EARTH, rIss * sinPsi) * RAD2DEG;
}
// Sun elevation angle (-90..+90 deg) at any lat/lon for current UTC time
static float calcSunElevationDeg(float latDeg, float lonDeg, time_t nowUtc)
{
  struct tm utcTm;
  gmtime_r(&nowUtc, &utcTm);
  int doy = utcTm.tm_yday + 1;
  float utcHours = utcTm.tm_hour + (utcTm.tm_min / 60.0f) + (utcTm.tm_sec / 3600.0f);

  float sunLat = -23.44f * cosf((360.0f / 365.0f) * (doy + 10) * 0.01745329f);
  float sunLon = (12.0f - utcHours) * 15.0f;
  while (sunLon > 180.0f) sunLon -= 360.0f;
  while (sunLon < -180.0f) sunLon += 360.0f;

  float lat1 = latDeg * 0.01745329f;
  float lat2 = sunLat * 0.01745329f;
  float dLon = (lonDeg - sunLon) * 0.01745329f;
  float cosPsi = sinf(lat1) * sinf(lat2) + cosf(lat1) * cosf(lat2) * cosf(dLon);
  float psiDeg = acosf(constrain(cosPsi, -1.0f, 1.0f)) * 57.29578f;

  return 90.0f - psiDeg;
}

static bool isIssInSunlight(float issLatDeg, float issLonDeg, time_t nowUtc)
{
  struct tm utcTm;
  gmtime_r(&nowUtc, &utcTm);
  int doy = utcTm.tm_yday + 1;
  float utcHours = utcTm.tm_hour + (utcTm.tm_min / 60.0f) + (utcTm.tm_sec / 3600.0f);

  float sunLat = -23.44f * cosf((360.0f / 365.0f) * (doy + 10) * 0.01745329f);
  float sunLon = (12.0f - utcHours) * 15.0f;
  while (sunLon > 180.0f) sunLon -= 360.0f;
  while (sunLon < -180.0f) sunLon += 360.0f;

  float lat1 = issLatDeg * 0.01745329f;
  float lat2 = sunLat * 0.01745329f;
  float dLon = (issLonDeg - sunLon) * 0.01745329f;
  float cosPsi = sinf(lat1) * sinf(lat2) + cosf(lat1) * cosf(lat2) * cosf(dLon);
  float psiDeg = acosf(constrain(cosPsi, -1.0f, 1.0f)) * 57.29578f;

  return (psiDeg < 110.0f);
}

static bool applyIssCoords(float lat, float lon, float alt, float vel, const String &apiVis)
{
  gIss.lat = lat;
  gIss.lon = lon;
  gIss.altKm = (alt > 100.0f) ? alt : 408.0f;
  gIss.velKmh = (vel > 1000.0f) ? vel : 27600.0f;

  if (apiVis.length() > 0)
  {
    gIss.visibility = apiVis;
  }
  else
  {
    float issSunEl = calcSunElevationDeg(lat, lon, time(nullptr));
    gIss.visibility = (issSunEl > -20.0f) ? "daylight" : "eclipsed";
  }
  gIss.valid = true;

  if (trailCount < TRAIL_MAX)
  {
    trailLat[trailCount] = lat;
    trailLon[trailCount] = lon;
    trailCount++;
  }
  else
  {
    for (int i = 1; i < TRAIL_MAX; i++)
    {
      trailLat[i - 1] = trailLat[i];
      trailLon[i - 1] = trailLon[i];
    }
    trailLat[TRAIL_MAX - 1] = lat;
    trailLon[TRAIL_MAX - 1] = lon;
  }

  if (lat > 35.0f && lat < 71.0f && lon > -11.0f && lon < 40.0f)
    gIss.overRegion = "Europe";
  else if (lat > 15.0f && lat < 72.0f && lon > -168.0f && lon < -52.0f)
    gIss.overRegion = "North America";
  else if (lat > -56.0f && lat < 13.0f && lon > -82.0f && lon < -34.0f)
    gIss.overRegion = "South America";
  else if (lat > -35.0f && lat < 37.0f && lon > -18.0f && lon < 52.0f)
    gIss.overRegion = "Africa";
  else if (lat > 5.0f && lat < 75.0f && lon >= 40.0f && lon < 180.0f)
    gIss.overRegion = "Asia";
  else if (lat > -48.0f && lat < -10.0f && lon > 110.0f && lon < 180.0f)
    gIss.overRegion = "Australia";
  else if (lat > -40.0f && lat < 25.0f && lon > 40.0f && lon < 115.0f)
    gIss.overRegion = "Indian Ocean";
  else if (lon > -70.0f && lon < 20.0f)
    gIss.overRegion = "Atlantic Ocean";
  else
    gIss.overRegion = "Pacific Ocean";

  return true;
}


static bool fetchIssLive()
{
  if (WiFi.status() != WL_CONNECTED)
    return false;

  // 1. Primary: WhereTheISS.at (HTTPS - exact same client setup as ota_updater.cpp)
  {
    WiFiClientSecure secClient;
    secClient.setInsecure();

    HTTPClient http;
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);
    http.setTimeout(5000);

    if (http.begin(secClient, "https://wheretheiss.at"))
    {
      int code = http.GET();
      if (code == HTTP_CODE_OK)
      {
        String payload = http.getString();
        http.end();

        auto getNum = [&](const char *k, float &out) -> bool {
          String tok = String('"') + k + "\":";
          int p = payload.indexOf(tok);
          if (p < 0) return false;
          int s = p + tok.length();
          while (s < (int)payload.length() && (payload[s] == ' ' || payload[s] == '"')) s++;
          int e = s;
          while (e < (int)payload.length() && (isdigit(payload[e]) || payload[e] == '.' || payload[e] == '-')) e++;
          if (e <= s) return false;
          out = payload.substring(s, e).toFloat();
          return true;
        };

        float lat = 0.0f, lon = 0.0f, alt = 408.0f, vel = 27600.0f;
        if (getNum("latitude", lat) && getNum("longitude", lon))
        {
          getNum("altitude", alt);
          getNum("velocity", vel);
          String vis = parseJsonStr(payload, "visibility");
          return applyIssCoords(lat, lon, alt, vel, vis);
        }
      }
      else
      {
        Serial.printf("[ISS] HTTPS error: %d\n", code);
        http.end();
      }
    }
  }

  // 2. Fallback: Open-Notify (Plain HTTP)
  {
    WiFiClient client;
    HTTPClient http;
    http.setTimeout(3500);

    if (http.begin(client, "http://api.open-notify.org/iss-now.json"))
    {
      int code = http.GET();
      if (code == HTTP_CODE_OK)
      {
        String payload = http.getString();
        http.end();
        String latStr = parseJsonStr(payload, "latitude");
        String lonStr = parseJsonStr(payload, "longitude");
        if (latStr.length() > 0 && lonStr.length() > 0)
        {
          return applyIssCoords(latStr.toFloat(), lonStr.toFloat(), 408.0f, 27600.0f, "");
        }
      }
      else
      {
        Serial.printf("[ISS] HTTP fallback error: %d\n", code);
        http.end();
      }
    }
  }

  return false;
}


static void latLonToMapXY(float lat, float lon, int16_t mx, int16_t my, int16_t mw, int16_t mh, int16_t &px, int16_t &py)
{
  px = mx + (int16_t)(((lon + 180.0f) / 360.0f) * (float)mw);
  py = my + (int16_t)(((90.0f - lat) / 180.0f) * (float)mh);
  px = constrain(px, mx + 2, mx + mw - 3);
  py = constrain(py, my + 2, my + mh - 3);
}

static void drawWorldContinents(int16_t mx, int16_t my, int16_t mw, int16_t mh)
{
  const uint16_t landCol = 0x2186;

  auto poly = [&](float lat1, float lon1, float lat2, float lon2, float lat3, float lon3) {
    int16_t x1, y1, x2, y2, x3, y3;
    latLonToMapXY(lat1, lon1, mx, my, mw, mh, x1, y1);
    latLonToMapXY(lat2, lon2, mx, my, mw, mh, x2, y2);
    latLonToMapXY(lat3, lon3, mx, my, mw, mh, x3, y3);
    tft.fillTriangle(x1, y1, x2, y2, x3, y3, landCol);
  };

  poly(70, -165, 70, -60, 25, -80);
  poly(70, -165, 25, -80, 15, -95);
  poly(12, -75, -5, -35, -55, -68);
  poly(12, -75, -55, -68, -20, -70);
  poly(70, -10, 70, 40, 36, 28);
  poly(70, -10, 36, 28, 36, -9);
  poly(36, -15, 32, 34, -35, 20);
  poly(36, -15, -35, 20, 5, -10);
  poly(72, 40, 70, 175, 10, 105);
  poly(72, 40, 10, 105, 8, 77);
  poly(-12, 130, -25, 153, -38, 145);
  poly(-12, 130, -38, 145, -32, 115);
}

static void renderIssScreen(bool focusAbroad)
{
  const int16_t mapX = 10;
  const int16_t mapY = 34;
  const int16_t mapW = 300;
  const int16_t mapH = 92;

  tft.fillRoundRect(mapX, mapY, mapW, mapH, 7, ISS_CARD_ALT);
  tft.drawRoundRect(mapX, mapY, mapW, mapH, 7, ISS_BORDER);

  int16_t eqY = mapY + mapH / 2;
  int16_t pmX = mapX + mapW / 2;
  tft.drawFastHLine(mapX + 2, eqY, mapW - 4, 0x18E3);
  tft.drawFastVLine(pmX, mapY + 2, mapH - 4, 0x18E3);

  drawWorldContinents(mapX, mapY, mapW, mapH);

  int16_t hx, hy;
  latLonToMapXY(HOME_LAT, HOME_LON, mapX, mapY, mapW, mapH, hx, hy);
  tft.fillCircle(hx, hy, 3, ISS_SUCCESS);

  int16_t ax = -1, ay = -1;
  if (hasCachedCoords)
  {
    latLonToMapXY(cachedLat, cachedLon, mapX, mapY, mapW, mapH, ax, ay);
    tft.fillCircle(ax, ay, 3, TFT_GOLD);
  }

  if (gIss.valid)
  {
    for (int i = 1; i < trailCount; i++)
    {
      int16_t x0, y0, x1, y1;
      latLonToMapXY(trailLat[i - 1], trailLon[i - 1], mapX, mapY, mapW, mapH, x0, y0);
      latLonToMapXY(trailLat[i], trailLon[i], mapX, mapY, mapW, mapH, x1, y1);
      if (abs(x1 - x0) < 120)
      {
        tft.drawLine(x0, y0, x1, y1, ISS_ACCENT_DK);
      }
    }

    int16_t ix, iy;
    latLonToMapXY(gIss.lat, gIss.lon, mapX, mapY, mapW, mapH, ix, iy);

    if (focusAbroad && hasCachedCoords)
      tft.drawLine(ix, iy, ax, ay, TFT_GOLD);
    else
      tft.drawLine(ix, iy, hx, hy, ISS_SUCCESS);

    tft.drawCircle(ix, iy, 6, ISS_ACCENT);
    tft.fillCircle(ix, iy, 3, TFT_WHITE);
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.fillCircle(mapX + 8, mapY + 8, 2, ISS_SUCCESS);
  tft.setTextColor(TFT_WHITE, ISS_CARD_ALT);
  tft.drawString("Home", mapX + 14, mapY + 5, 1);

  if (hasCachedCoords)
  {
    tft.fillCircle(mapX + 52, mapY + 8, 2, TFT_GOLD);
    tft.drawString(String(gWhere), mapX + 58, mapY + 5, 1);
  }

  tft.fillRoundRect(10, 131, 300, 53, 7, ISS_CARD);
  tft.drawRoundRect(10, 131, 300, 53, 7, ISS_BORDER);

  if (!gIss.valid)
  {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(ISS_ACCENT, ISS_CARD);
    tft.drawString("Acquiring ISS orbital telemetry...", 160, 157, 2);
    tft.setTextDatum(TL_DATUM);
    return;
  }

  float homeDistKm = calcDistanceKm(HOME_LAT, HOME_LON, gIss.lat, gIss.lon);
  float abroadDistKm = hasCachedCoords ? calcDistanceKm(cachedLat, cachedLon, gIss.lat, gIss.lon) : 0.0f;

  float obsLat = (focusAbroad && hasCachedCoords) ? cachedLat : HOME_LAT;
  float obsLon = (focusAbroad && hasCachedCoords) ? cachedLon : HOME_LON;
  float azDeg = 0.0f, elDeg = 0.0f;
  String compassDir = "N";
  calcAzimuthElevation(obsLat, obsLon, gIss.lat, gIss.lon, gIss.altKm, azDeg, elDeg, compassDir);

  int azRounded = ((int)roundf(azDeg)) % 360;
  int elRounded = (int)roundf(elDeg);
  bool aboveHorizon = (elRounded > 0);
  bool issSunlit = (gIss.visibility == "daylight");
  float obsSunEl = calcSunElevationDeg(obsLat, obsLon, time(nullptr));
  bool skyDark = (obsSunEl <= -6.0f);
  bool trulyVisible = (aboveHorizon && issSunlit && skyDark);

  // Draw Visibility Status Badge in top-right corner of the map
  String visLabel = "Not Visible";
  uint16_t pillBg = ISS_CARD;
  uint16_t pillBorder = ISS_BORDER;
  uint16_t pillText = ISS_TEXT_MUTED;

  if (trulyVisible)
  {
    visLabel = "VISIBLE NOW!";
    pillBg = 0x0386;      // Deep emerald fill
    pillBorder = ISS_SUCCESS;
    pillText = TFT_WHITE;
  }
  else if (aboveHorizon && issSunlit && !skyDark)
  {
    visLabel = "Too Bright";
    pillBg = 0x4200;      // Warm amber fill
    pillBorder = TFT_GOLD;
    pillText = TFT_GOLD;
  }
  else if (aboveHorizon && !issSunlit)
  {
    visLabel = "In Shadow";
    pillBg = ISS_CARD;
    pillBorder = ISS_ACCENT_DK;
    pillText = ISS_ACCENT;
  }

  int16_t pillW = 76;
  int16_t pillH = 14;
  int16_t pillX = mapX + mapW - pillW - 4;
  int16_t pillY = mapY + 4;
  tft.fillRoundRect(pillX, pillY, pillW, pillH, 4, pillBg);
  tft.drawRoundRect(pillX, pillY, pillW, pillH, 4, pillBorder);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(pillText, pillBg);
  tft.drawString(visLabel, pillX + (pillW / 2), pillY + (pillH / 2), 1);
  tft.setTextDatum(TL_DATUM);

  String elSign = (elRounded > 0) ? "+" : "";
  String prefix = "Look " + String(azRounded);
  String suffix = " (" + compassDir + ") " + elSign + String(elRounded);

  uint16_t lookCol = trulyVisible ? ISS_SUCCESS : (aboveHorizon ? TFT_GOLD : ISS_ACCENT);

  // Row 1 Right: "Look 338° (NNW) -18°" with crisp degree circles
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(lookCol, ISS_CARD);
  int sufW = tft.textWidth(suffix, 2);
  int preW = tft.textWidth(prefix, 2);
  int sufX = 296 - sufW;
  int preX = sufX - 6 - preW;

  tft.drawString(prefix, preX, 136, 2);
  tft.drawCircle(preX + preW + 2, 139, 2, lookCol);
  tft.drawString(suffix, sufX, 136, 2);
  tft.drawCircle(300, 139, 2, lookCol);

  // Row 1 Left: Region (shortened so it never overlaps Look readout)
  tft.setTextColor(ISS_TEXT_MUTED, ISS_CARD);
  tft.drawString("Over:", 16, 136, 2);
  tft.setTextColor(TFT_WHITE, ISS_CARD);
  String regShort = gIss.overRegion;
  if (regShort == "North America") regShort = "N. America";
  else if (regShort == "South America") regShort = "S. America";
  else if (regShort == "Atlantic Ocean") regShort = "Atlantic";
  else if (regShort == "Pacific Ocean") regShort = "Pacific";
  else if (regShort == "Indian Ocean") regShort = "Indian Ocn";
  tft.drawString(regShort, 52, 136, 2);

  // Row 2: Distance to Home vs Abroad
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(ISS_SUCCESS, ISS_CARD);
  tft.drawString("Home: " + String((int)roundf(homeDistKm)) + "km", 16, 158, 2);

  if (hasCachedCoords)
  {
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(TFT_GOLD, ISS_CARD);
    String destShort = String(gWhere);
    if (destShort.length() > 10)
      destShort = destShort.substring(0, 10);
    tft.drawString(destShort + ": " + String((int)roundf(abroadDistKm)) + "km", 302, 158, 2);
  }
  else
  {
    tft.setTextDatum(TR_DATUM);
    tft.setTextColor(ISS_TEXT_MUTED, ISS_CARD);
    tft.drawString("Alt: " + String((int)roundf(gIss.altKm)) + "km", 302, 158, 2);
  }

  tft.setTextDatum(TL_DATUM);
}


void openIssTrackerScreen()
{
  drawModernHeader("Live ISS Tracker");

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(ISS_ACCENT, ISS_CARD);
  tft.drawString("NORAD 25544", 310, 14, 2);
  tft.setTextDatum(TL_DATUM);

  tft.drawFastHLine(10, 189, 300, ISS_BORDER);
  const int16_t focusX = 10;
  const int16_t backX = 224;
  const int16_t btnY = 197;
  const int16_t focusW = 206;
  const int16_t backW = 86;
  const int16_t btnH = 34;

  bool focusAbroad = hasCachedCoords;
  drawModernButton(focusX, btnY, focusW, btnH,
                   focusAbroad ? ("Focus: " + String(gWhere)) : "Focus: Home (UK)",
                   ISS_CARD, ISS_BORDER, focusAbroad ? TFT_GOLD : ISS_SUCCESS);
  drawModernButton(backX, btnY, backW, btnH, "Back", ISS_ACCENT_DK, ISS_ACCENT, TFT_WHITE);

  renderIssScreen(focusAbroad);

  unsigned long lastFetchMs = millis() - 4650UL;
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        break;
      }
      if ((tx >= focusX && tx <= (focusX + focusW) && ty >= btnY && ty <= (btnY + btnH)) ||
          (ty >= 34 && ty <= 184))
      {
        if (hasCachedCoords)
        {
          focusAbroad = !focusAbroad;
          LcarsAudio::beepHigh();
          drawModernButton(focusX, btnY, focusW, btnH,
                           focusAbroad ? ("Focus: " + String(gWhere)) : "Focus: Home (UK)",
                           ISS_CARD, ISS_BORDER, focusAbroad ? TFT_GOLD : ISS_SUCCESS);
          renderIssScreen(focusAbroad);
        }
      }
    }
    wasTouching = touching;

    unsigned long now = millis();
    if (now - lastFetchMs >= 5000UL)
    {
      lastFetchMs = now;
      bool hadValid = gIss.valid;
      if (fetchIssLive())
      {
        if (!hadValid)
          LcarsAudio::beepConfirm();
        renderIssScreen(focusAbroad);
      }
    }

    delay(25);
  }
}
