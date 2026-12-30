#include "iss.h"
#include "display_config.h"
#include "audio.h"
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <time.h>
#include <math.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern char gWhere[];
extern char gHomeWhere[];
extern float cachedLat;
extern float cachedLon;
extern bool hasCachedCoords;
extern float homeLat;
extern float homeLon;
extern bool hasHomeCoords;

extern void drawModernHeader(const char *title, const char *badgeText = nullptr);
extern void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE);
extern bool getTouchPixel(uint16_t &x, uint16_t &y);


static constexpr uint16_t ISS_BG         = 0x0000;
static constexpr uint16_t ISS_CARD       = 0x18E3;
static constexpr uint16_t ISS_CARD_ALT   = 0x10A2;
static constexpr uint16_t ISS_BORDER     = 0x39E7;
static constexpr uint16_t ISS_ACCENT     = 0x067F;
static constexpr uint16_t ISS_ACCENT_DK  = 0x02B0;
static constexpr uint16_t ISS_SUCCESS    = 0x07E8;
static constexpr uint16_t ISS_TEXT_MUTED = 0x9CD3;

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
static portMUX_TYPE gIssMux = portMUX_INITIALIZER_UNLOCKED;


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

extern long getEffectiveDestOffsetSec();

struct VisiblePassPrediction
{
  bool found = false;
  time_t peakEpochUtc = 0;
  int maxElDeg = 0;
  String compassDir = "N";
};
// Predict next visible pass (El >= 10 deg, ISS sunlit, observer sky dark) over next 72h
static VisiblePassPrediction predictNextVisiblePass(float obsLatDeg, float obsLonDeg,
                                                    float curIssLat, float curIssLon, float curIssAltKm,
                                                    bool ascending, time_t nowUtc)
{
  VisiblePassPrediction res;
  constexpr float DEG2RAD = 0.01745329f;
  constexpr float RAD2DEG = 57.29578f;
  constexpr float SIN_INC = 0.78413f; // sin(51.64 deg)
  constexpr float COS_INC = 0.62060f; // cos(51.64 deg)
  constexpr float OMEGA_ORB = 2.0f * PI / 5561.0f; // 92.68 min orbital period
  constexpr float EARTH_ROT_DEG_S = (360.0f / 86164.0f) + (5.0f / 86400.0f);

  float sinU = constrain(sinf(curIssLat * DEG2RAD) / SIN_INC, -1.0f, 1.0f);
  float u0 = asinf(sinU);
  if (!ascending)
    u0 = PI - u0;

  float dLonNode0 = atan2f(COS_INC * sinf(u0), cosf(u0)) * RAD2DEG;
  float raan0 = curIssLon - dLonNode0;

  bool inPass = false;
  float bestEl = 0.0f;

  for (long dt = 60; dt <= 259200L; dt += 90)
  {
    float u = u0 + OMEGA_ORB * (float)dt;
    float pLat = asinf(constrain(SIN_INC * sinf(u), -1.0f, 1.0f)) * RAD2DEG;
    float dLonNode = atan2f(COS_INC * sinf(u), cosf(u)) * RAD2DEG;
    float pLon = fmodf(raan0 + dLonNode - EARTH_ROT_DEG_S * (float)dt + 540.0f, 360.0f) - 180.0f;

    time_t tFut = nowUtc + dt;
    float obsSunEl = calcSunElevationDeg(obsLatDeg, obsLonDeg, tFut);
    if (obsSunEl > -6.0f)
    {
      if (inPass) break;
      continue;
    }

    float issSunEl = calcSunElevationDeg(pLat, pLon, tFut);
    if (issSunEl <= -20.0f)
    {
      if (inPass) break;
      continue;
    }

    float az = 0.0f, el = 0.0f;
    String dir;
    calcAzimuthElevation(obsLatDeg, obsLonDeg, pLat, pLon, curIssAltKm, az, el, dir);

    if (el >= 10.0f)
    {
      inPass = true;
      res.found = true;
      if (el > bestEl)
      {
        bestEl = el;
        res.maxElDeg = (int)roundf(el);
        res.compassDir = dir;
        res.peakEpochUtc = tFut;
      }
    }
    else if (inPass)
    {
      break; // Finished tracking the peak of the next visible pass
    }
  }

  return res;
}


static constexpr int TRAIL_MAX = 140;           // 140 points x 30s = 70 mins (~3/4 of one orbit, never overlaps)
static constexpr unsigned long TRAIL_STEP_MS = 30000UL;
static constexpr unsigned long TRAIL_MAX_AGE_MS = 4200000UL; // 70 minutes
static float trailLat[TRAIL_MAX];
static float trailLon[TRAIL_MAX];
static unsigned long trailMs[TRAIL_MAX];
static int trailCount = 0;

static bool applyIssCoords(float lat, float lon, float alt, float vel, const String &apiVis)
{
  String visVal = apiVis;
  if (visVal.length() == 0)
  {
    float issSunEl = calcSunElevationDeg(lat, lon, time(nullptr));
    visVal = (issSunEl > -20.0f) ? "daylight" : "eclipsed";
  }

  const char *regionName = "Pacific Ocean";
  if (lat > 35.0f && lat < 71.0f && lon > -11.0f && lon < 40.0f)
    regionName = "Europe";
  else if (lat > 15.0f && lat < 72.0f && lon > -168.0f && lon < -52.0f)
    regionName = "North America";
  else if (lat > -56.0f && lat < 13.0f && lon > -82.0f && lon < -34.0f)
    regionName = "South America";
  else if (lat > -35.0f && lat < 37.0f && lon > -18.0f && lon < 52.0f)
    regionName = "Africa";
  else if (lat > 5.0f && lat < 75.0f && lon >= 40.0f && lon < 180.0f)
    regionName = "Asia";
  else if (lat > -48.0f && lat < -10.0f && lon > 110.0f && lon < 180.0f)
    regionName = "Australia";
  else if (lat > -40.0f && lat < 25.0f && lon > 40.0f && lon < 115.0f)
    regionName = "Indian Ocean";
  else if (lon > -70.0f && lon < 20.0f)
    regionName = "Atlantic Ocean";

  taskENTER_CRITICAL(&gIssMux);
  gIss.lat = lat;
  gIss.lon = lon;
  gIss.altKm = (alt > 100.0f) ? alt : 408.0f;
  gIss.velKmh = (vel > 1000.0f) ? vel : 27600.0f;
  gIss.visibility = visVal;
  gIss.overRegion = regionName;
  gIss.valid = true;
  taskEXIT_CRITICAL(&gIssMux);

  unsigned long now = millis();

  // Prune points older than 70 minutes so the trail never wraps over a previous orbit
  int dropCount = 0;
  while (dropCount < trailCount && (now - trailMs[dropCount] > TRAIL_MAX_AGE_MS))
  {
    dropCount++;
  }
  if (dropCount > 0)
  {
    for (int i = dropCount; i < trailCount; i++)
    {
      trailLat[i - dropCount] = trailLat[i];
      trailLon[i - dropCount] = trailLon[i];
      trailMs[i - dropCount] = trailMs[i];
    }
    trailCount -= dropCount;
  }

  // Record a new breadcrumb every 30s (live tip still connects smoothly every 10s)
  unsigned long stepNeeded = (trailCount < 2) ? 8000UL : TRAIL_STEP_MS;
  if (trailCount == 0 || (now - trailMs[trailCount - 1] >= stepNeeded))
  {
    if (trailCount < TRAIL_MAX)
    {
      trailLat[trailCount] = lat;
      trailLon[trailCount] = lon;
      trailMs[trailCount] = now;
      trailCount++;
    }
    else
    {
      for (int i = 1; i < TRAIL_MAX; i++)
      {
        trailLat[i - 1] = trailLat[i];
        trailLon[i - 1] = trailLon[i];
        trailMs[i - 1] = trailMs[i];
      }
      trailLat[TRAIL_MAX - 1] = lat;
      trailLon[TRAIL_MAX - 1] = lon;
      trailMs[TRAIL_MAX - 1] = now;
    }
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

// ============================================================================
// IMPORTANT: Why fetchIssLive() uses a raw WiFiClientSecure socket instead of
// Arduino HTTPClient:
// 1. Subdomain Routing / SNI: On ESP32 Arduino (espressif32@6.7.0), passing
//    https://wheretheiss.at... or http://open-notify.org... into
//    HTTPClient::begin(client, url) causes virtual-host routing to fall back
//    to the root HTML homepages (<!DOCTYPE html>...) instead of the JSON API.
// 2. Chunked Transfer Encoding: HTTP/1.1 chunked responses from wheretheiss.at
//    can corrupt JSON parsing unless HTTP/1.0 is used WITH an explicit Host
//    header ("Host: api.wheretheiss.at").
// 3. Heap / TLS Memory: Calling topTimeSprite.deleteSprite() and
//    countdownFgSprite.deleteSprite() in openIssTrackerScreen() frees ~46 KB
//    of contiguous DRAM so mbedTLS never stalls or runs out of heap.
// 4. Do NOT call client.setTimeout() with small integers (it takes ms, not s),
//    and do NOT replace this socket request with HTTPClient::begin().
// ============================================================================

static bool fetchIssLive()
{
  if (WiFi.status() != WL_CONNECTED)
    return false;

  WiFiClientSecure client;
  client.setInsecure();

  if (!client.connect("api.wheretheiss.at", 443))
  {
    Serial.println("[ISS] Connect failed");
    return false;
  }

  client.print(
      "GET /v1/satellites/25544 HTTP/1.0\r\n"
      "Host: api.wheretheiss.at\r\n"
      "User-Agent: ESP32\r\n"
      "Accept: application/json\r\n"
      "Connection: close\r\n\r\n");

  unsigned long startMs = millis();
  while (client.connected() && !client.available())
  {
    if (millis() - startMs > 4000UL)
    {
      Serial.println("[ISS] Response timeout");
      client.stop();
      return false;
    }
    delay(10);
  }

  // Skip HTTP headers until blank line
  while (client.available())
  {
    String line = client.readStringUntil('\n');
    if (line == "\r" || line.length() == 0)
      break;
  }

  String payload = client.readString();
  client.stop();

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
    Serial.printf("[ISS] OK: %.2f, %.2f (%s)\n", lat, lon, vis.c_str());
    return applyIssCoords(lat, lon, alt, vel, vis);
  }

  Serial.printf("[ISS] Bad body (len=%d): %.80s\n", payload.length(), payload.c_str());
  return false;
}

// ============================================================================
// Non-Blocking Core 0 Background Fetcher (keeps UI & Touch 100% instant)
// ============================================================================
static volatile bool gIssTaskActive = false;
static volatile bool gIssTaskShouldRun = false;
static volatile bool gIssNeedsRedraw = false;
static volatile bool gIssFirstLockBeep = false;

static void issFetchTask(void *pvParameters)
{
  (void)pvParameters;
  unsigned long lastRunMs = 0;

  while (gIssTaskShouldRun)
  {
    unsigned long now = millis();
    unsigned long interval = gIss.valid ? 10000UL : 2500UL;

    if (lastRunMs == 0 || (now - lastRunMs >= interval))
    {
      lastRunMs = now;
      bool hadValid = gIss.valid;
      if (fetchIssLive() && gIssTaskShouldRun)
      {
        if (!hadValid)
          gIssFirstLockBeep = true;
        gIssNeedsRedraw = true;
      }
    }

    vTaskDelay(pdMS_TO_TICKS(50));
  }

  gIssTaskActive = false;
  vTaskDelete(nullptr);
}

static void latLonToMapXY(float lat, float lon, int16_t mx, int16_t my, int16_t mw, int16_t mh, int16_t &px, int16_t &py)
{
  px = mx + (int16_t)(((lon + 180.0f) / 360.0f) * (float)mw);
  py = my + (int16_t)(((90.0f - lat) / 180.0f) * (float)mh);
  px = constrain(px, mx + 2, mx + mw - 3);
  py = constrain(py, my + 2, my + mh - 3);
}


// Continent polygons in PROGMEM: {lon_deg, lat_deg} pairs
static const int16_t POLY_NAM[] PROGMEM = {
  -168,66, -162,71, -135,70, -95,72, -80,68, -64,60, -55,50, -66,44,
  -75,36, -81,25, -83,30, -90,29, -97,26, -96,19, -87,21, -83,10,
  -78,8, -85,12, -93,16, -105,20, -110,24, -114,31, -118,34, -124,42,
  -125,49, -137,58, -150,61, -162,55, -165,61
};
static const int16_t POLY_GRN[] PROGMEM = {
  -56,60, -44,60, -22,70, -18,77, -35,83, -60,82, -72,77, -58,68
};
static const int16_t POLY_SAM[] PROGMEM = {
  -78,9, -71,12, -60,7, -50,1, -35,-6, -38,-14, -41,-22, -48,-26,
  -53,-33, -62,-39, -66,-46, -68,-54, -74,-53, -73,-42, -71,-30,
  -71,-18, -81,-5, -79,2
};
static const int16_t POLY_EUR[] PROGMEM = {
  -9,37, -9,43, -2,43, -4,48, 2,51, 8,54, 9,57, 5,59, 10,64, 20,70,
  28,71, 30,66, 22,64, 18,60, 14,55, 24,55, 30,60, 40,65, 42,45,
  29,41, 24,38, 16,38, 13,44, 7,43, 3,42, -5,36
};
static const int16_t POLY_UK[] PROGMEM = {
  -6,50, 1,51, 1,53, -2,55, -2,58, -5,58, -5,55, -4,52
};
static const int16_t POLY_AFR[] PROGMEM = {
  -17,15, -13,28, -6,35, 10,37, 11,33, 20,32, 32,31, 34,27,
  43,12, 51,12, 41,-2, 40,-15, 35,-24, 28,-33, 18,-34, 15,-26,
  12,-16, 12,-6, 9,4, 2,6, -8,5, -16,11
};
static const int16_t POLY_MAD[] PROGMEM = {
  49,-12, 50,-16, 47,-25, 44,-25, 44,-16
};
static const int16_t POLY_ASIA[] PROGMEM = {
  28,41, 40,42, 42,45, 40,65, 60,70, 80,73, 105,77, 135,72, 165,68,
  178,66, 162,56, 156,51, 142,54, 135,44, 129,35, 126,40, 121,39,
  122,31, 117,23, 108,21, 109,12, 103,2, 99,8, 97,16, 91,22,
  86,20, 80,8, 77,8, 72,21, 67,25, 56,26, 48,30, 56,22,
  53,16, 44,13, 35,28, 35,36
};
static const int16_t POLY_JPN[] PROGMEM = {
  130,31, 136,34, 141,38, 145,44, 140,42, 136,37, 130,34
};
static const int16_t POLY_IDN[] PROGMEM = {
  96,5, 105,-6, 115,-8, 120,-8, 118,-1, 110,1, 102,0
};
static const int16_t POLY_AUS[] PROGMEM = {
  114,-22, 122,-17, 131,-12, 136,-12, 136,-15, 142,-11, 146,-19,
  153,-28, 150,-37, 141,-38, 136,-34, 130,-32, 115,-34, 113,-26
};
static const int16_t POLY_NZL[] PROGMEM = {
  173,-35, 178,-38, 174,-42, 167,-46, 170,-42, 175,-40
};

static void drawLandPolygon(const int16_t *ptsProgmem, int numPts,
                            int16_t mx, int16_t my, int16_t mw, int16_t mh,
                            uint16_t fillCol, uint16_t coastCol)
{
  if (numPts < 3 || numPts > 40)
    return;

  int16_t px[40];
  int16_t py[40];
  int16_t minY = my + mh;
  int16_t maxY = my;

  for (int i = 0; i < numPts; i++)
  {
    float lon = (float)(int16_t)pgm_read_word(&ptsProgmem[i * 2]);
    float lat = (float)(int16_t)pgm_read_word(&ptsProgmem[i * 2 + 1]);
    latLonToMapXY(lat, lon, mx, my, mw, mh, px[i], py[i]);
    if (py[i] < minY) minY = py[i];
    if (py[i] > maxY) maxY = py[i];
  }

  // Scanline fill
  int16_t nodeX[40];
  for (int16_t y = minY; y <= maxY; y++)
  {
    int nodes = 0;
    int j = numPts - 1;
    for (int i = 0; i < numPts; i++)
    {
      if ((py[i] < y && py[j] >= y) || (py[j] < y && py[i] >= y))
      {
        nodeX[nodes++] = px[i] + (int16_t)(((int32_t)(y - py[i]) * (px[j] - px[i])) / (py[j] - py[i]));
      }
      j = i;
    }

    for (int i = 0; i < nodes - 1; i++)
    {
      for (int k = i + 1; k < nodes; k++)
      {
        if (nodeX[i] > nodeX[k])
        {
          int16_t tmp = nodeX[i];
          nodeX[i] = nodeX[k];
          nodeX[k] = tmp;
        }
      }
    }

    for (int i = 0; i + 1 < nodes; i += 2)
    {
      int16_t x0 = max((int16_t)(mx + 2), nodeX[i]);
      int16_t x1 = min((int16_t)(mx + mw - 3), nodeX[i + 1]);
      if (x1 >= x0)
      {
        tft.drawFastHLine(x0, y, x1 - x0 + 1, fillCol);
      }
    }
  }

  // Crisp coastline outline
  for (int i = 0; i < numPts; i++)
  {
    int next = (i + 1) % numPts;
    tft.drawLine(px[i], py[i], px[next], py[next], coastCol);
  }
}

static void drawWorldContinents(int16_t mx, int16_t my, int16_t mw, int16_t mh)
{
  const uint16_t landFill = 0x1A47;
  const uint16_t coastCol = 0x3B8B;

  int16_t tx, capY, canY;
  latLonToMapXY(23.4f, 0.0f, mx, my, mw, mh, tx, canY);
  latLonToMapXY(-23.4f, 0.0f, mx, my, mw, mh, tx, capY);
  for (int16_t x = mx + 4; x < mx + mw - 4; x += 6)
  {
    tft.drawPixel(x, canY, 0x18E3);
    tft.drawPixel(x, capY, 0x18E3);
  }

  drawLandPolygon(POLY_NAM,  sizeof(POLY_NAM) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_GRN,  sizeof(POLY_GRN) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_SAM,  sizeof(POLY_SAM) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_EUR,  sizeof(POLY_EUR) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_UK,   sizeof(POLY_UK) / 4,   mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_AFR,  sizeof(POLY_AFR) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_MAD,  sizeof(POLY_MAD) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_ASIA, sizeof(POLY_ASIA) / 4, mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_JPN,  sizeof(POLY_JPN) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_IDN,  sizeof(POLY_IDN) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_AUS,  sizeof(POLY_AUS) / 4,  mx, my, mw, mh, landFill, coastCol);
  drawLandPolygon(POLY_NZL,  sizeof(POLY_NZL) / 4,  mx, my, mw, mh, landFill, coastCol);
}

static void renderIssScreen(bool focusAbroad)
{
  taskENTER_CRITICAL(&gIssMux);
  IssTelemetry snap = gIss;
  taskEXIT_CRITICAL(&gIssMux);

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const uint8_t smFnt = big ? 2 : 1;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 51);
  const int16_t mapX = big ? 20 : 10;
  const int16_t mapY = hdrH + (big ? 12 : 6);
  const int16_t mapW = DISP_W - (mapX * 2);
  const int16_t cardH = big ? 96 : 53;
  const int16_t gapY = big ? 10 : 5;
  const int16_t cardY = footY - cardH - (big ? 10 : 5);
  const int16_t mapH = cardY - mapY - gapY;

  tft.fillRoundRect(mapX, mapY, mapW, mapH, 7, ISS_CARD_ALT);
  tft.drawRoundRect(mapX, mapY, mapW, mapH, 7, ISS_BORDER);

  int16_t eqY = mapY + mapH / 2;
  int16_t pmX = mapX + mapW / 2;
  tft.drawFastHLine(mapX + 2, eqY, mapW - 4, 0x18E3);
  tft.drawFastVLine(pmX, mapY + 2, mapH - 4, 0x18E3);

  drawWorldContinents(mapX, mapY, mapW, mapH);

  int16_t hx, hy;
  latLonToMapXY(homeLat, homeLon, mapX, mapY, mapW, mapH, hx, hy);
  tft.fillCircle(hx, hy, big ? 5 : 3, ISS_SUCCESS);

  int16_t ax = -1, ay = -1;
  if (hasCachedCoords)
  {
    latLonToMapXY(cachedLat, cachedLon, mapX, mapY, mapW, mapH, ax, ay);
    tft.fillCircle(ax, ay, big ? 5 : 3, TFT_GOLD);
  }

  if (snap.valid)
  {
    tft.setViewport(mapX + 1, mapY + 1, mapW - 2, mapH - 2, false);

    for (int i = 1; i < trailCount; i++)
    {
      int16_t x0, y0, x1, y1;
      latLonToMapXY(trailLat[i - 1], trailLon[i - 1], mapX, mapY, mapW, mapH, x0, y0);
      latLonToMapXY(trailLat[i], trailLon[i], mapX, mapY, mapW, mapH, x1, y1);

      if (abs(x1 - x0) < (mapW / 2))
      {
        uint8_t alpha = (uint8_t)map(i, 1, max(2, trailCount), 45, 220);
        uint16_t segCol = tft.alphaBlend(alpha, ISS_ACCENT, ISS_CARD_ALT);
        tft.drawLine(x0, y0, x1, y1, segCol);
      }
    }

    int16_t ix, iy;
    latLonToMapXY(snap.lat, snap.lon, mapX, mapY, mapW, mapH, ix, iy);

    if (trailCount > 0)
    {
      int16_t lastX, lastY;
      latLonToMapXY(trailLat[trailCount - 1], trailLon[trailCount - 1], mapX, mapY, mapW, mapH, lastX, lastY);
      if (abs(ix - lastX) < (mapW / 2))
      {
        tft.drawLine(lastX, lastY, ix, iy, ISS_ACCENT);
      }
    }

    if (focusAbroad && hasCachedCoords)
      tft.drawLine(ix, iy, ax, ay, TFT_GOLD);
    else
      tft.drawLine(ix, iy, hx, hy, ISS_SUCCESS);

    tft.drawCircle(ix, iy, big ? 10 : 6, ISS_ACCENT);
    tft.fillCircle(ix, iy, big ? 5 : 3, TFT_WHITE);

    tft.resetViewport();
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(smFnt);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  int16_t legY = mapY + (big ? 10 : 6);
  tft.fillCircle(mapX + (big ? 14 : 8), legY + (big ? 6 : 2), big ? 4 : 2, ISS_SUCCESS);
  tft.setTextColor(TFT_WHITE, ISS_CARD_ALT);
  tft.drawString("Home", mapX + (big ? 24 : 14), legY, smFnt);

  if (hasCachedCoords)
  {
    int16_t dOff = big ? 105 : 52;
    tft.fillCircle(mapX + dOff, legY + (big ? 6 : 2), big ? 4 : 2, TFT_GOLD);
    tft.drawString(String(gWhere), mapX + dOff + (big ? 10 : 6), legY, smFnt);
  }

  tft.fillRoundRect(mapX, cardY, mapW, cardH, 7, ISS_CARD);
  tft.drawRoundRect(mapX, cardY, mapW, cardH, 7, ISS_BORDER);

  if (!snap.valid)
  {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(ISS_ACCENT, ISS_CARD);
    tft.drawString("Acquiring ISS orbital telemetry...", DISP_W / 2, cardY + (cardH / 2), fnt);
    tft.setTextDatum(TL_DATUM);
    return;
  }

  float homeDistKm = calcDistanceKm(homeLat, homeLon, snap.lat, snap.lon);
  float abroadDistKm = hasCachedCoords ? calcDistanceKm(cachedLat, cachedLon, snap.lat, snap.lon) : 0.0f;

  float obsLat = (focusAbroad && hasCachedCoords) ? cachedLat : homeLat;
  float obsLon = (focusAbroad && hasCachedCoords) ? cachedLon : homeLon;
  float azDeg = 0.0f, elDeg = 0.0f;
  String compassDir = "N";
  calcAzimuthElevation(obsLat, obsLon, snap.lat, snap.lon, snap.altKm, azDeg, elDeg, compassDir);

  int azRounded = ((int)roundf(azDeg)) % 360;
  int elRounded = (int)roundf(elDeg);
  bool aboveHorizon = (elRounded > 0);
  bool issSunlit = (snap.visibility == "daylight");
  float obsSunEl = calcSunElevationDeg(obsLat, obsLon, time(nullptr));
  bool skyDark = (obsSunEl <= -6.0f);
  bool trulyVisible = (aboveHorizon && issSunlit && skyDark);

  static bool wasTrulyVisible = false;
  static bool lastFocusAbroad = false;
  if (focusAbroad != lastFocusAbroad)
  {
    lastFocusAbroad = focusAbroad;
    wasTrulyVisible = false;
  }
  if (trulyVisible && !wasTrulyVisible)
  {
    LcarsAudio::beepBoot();
  }
  wasTrulyVisible = trulyVisible;

  String visLabel = "Not Visible";
  uint16_t pillBg = ISS_CARD;
  uint16_t pillBorder = ISS_BORDER;
  uint16_t pillText = ISS_TEXT_MUTED;

  if (trulyVisible)
  {
    visLabel = "VISIBLE NOW!";
    pillBg = 0x0386;
    pillBorder = ISS_SUCCESS;
    pillText = TFT_WHITE;
  }
  else if (aboveHorizon && issSunlit && !skyDark)
  {
    visLabel = "Too Bright";
    pillBg = 0x4200;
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

  int16_t pillW = big ? 136 : 76;
  int16_t pillH = big ? 24 : 14;
  int16_t pillX = mapX + mapW - pillW - (big ? 8 : 4);
  int16_t pillY = mapY + (big ? 8 : 4);
  tft.fillRoundRect(pillX, pillY, pillW, pillH, 4, pillBg);
  tft.drawRoundRect(pillX, pillY, pillW, pillH, 4, pillBorder);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(pillText, pillBg);
  tft.drawString(visLabel, pillX + (pillW / 2), pillY + (pillH / 2), smFnt);

  String passPre = "Next Pass: Calculating...";
  String passSuf = "";
  bool hasDegDot = false;

  if (trailCount >= 2)
  {
    bool ascending = (trailLat[trailCount - 1] >= trailLat[trailCount - 2]);
    static VisiblePassPrediction sCachedPred; static bool sLastPredAbroad = false; static time_t sLastPredCalc = 0; if (focusAbroad != sLastPredAbroad) { sLastPredAbroad = focusAbroad; sLastPredCalc = 0; sCachedPred = VisiblePassPrediction{}; } time_t nowP = time(nullptr); if (sLastPredCalc == 0 || (nowP - sLastPredCalc > 600) || (sCachedPred.found && nowP > sCachedPred.peakEpochUtc + 600)) { sCachedPred = predictNextVisiblePass(obsLat, obsLon, snap.lat, snap.lon, snap.altKm, ascending, nowP); sLastPredCalc = nowP; } VisiblePassPrediction pred = sCachedPred;
    if (pred.found)
    {
      struct tm pTm;
      if (focusAbroad && hasCachedCoords)
      {
        time_t destEp = pred.peakEpochUtc + getEffectiveDestOffsetSec();
        gmtime_r(&destEp, &pTm);
      }
      else
      {
        localtime_r(&pred.peakEpochUtc, &pTm);
      }

      const char *wDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
      char tBuf[16];
      snprintf(tBuf, sizeof(tBuf), "%s %02d:%02d", wDays[constrain(pTm.tm_wday, 0, 6)], pTm.tm_hour, pTm.tm_min);

      passPre = "Next Pass: " + String(tBuf) + " (" + pred.compassDir + " Elevation " + String(pred.maxElDeg);
      passSuf = ")";
      hasDegDot = true;
    }
    else
    {
      passPre = "Next Pass: None in 72h";
    }
  }

  int16_t botPillW = big ? (hasDegDot ? 440 : 320) : (hasDegDot ? 256 : 196);
  int16_t botPillH = big ? 22 : 13;
  int16_t botPillX = mapX + (mapW - botPillW) / 2;
  int16_t botPillY = mapY + mapH - botPillH - (big ? 6 : 3);
  tft.fillRoundRect(botPillX, botPillY, botPillW, botPillH, 4, ISS_CARD);
  tft.drawRoundRect(botPillX, botPillY, botPillW, botPillH, 4, ISS_BORDER);

  if (hasDegDot)
  {
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(ISS_ACCENT, ISS_CARD);
    int preW = tft.textWidth(passPre, smFnt);
    int sufW = tft.textWidth(passSuf, smFnt);
    int totW = preW + 6 + sufW;
    int tx = botPillX + (botPillW - totW) / 2;
    int ty = botPillY + (botPillH / 2);

    tft.drawString(passPre, tx, ty, smFnt);
    tft.drawCircle(tx + preW + 2, ty - (big ? 4 : 2), big ? 2 : 1, ISS_ACCENT);
    tft.drawString(passSuf, tx + preW + 6, ty, smFnt);
  }
  else
  {
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(ISS_ACCENT, ISS_CARD);
    tft.drawString(passPre, botPillX + (botPillW / 2), botPillY + (botPillH / 2), smFnt);
  }
  tft.setTextDatum(TL_DATUM);

  int16_t row1Y = cardY + (big ? 12 : 5);
  int16_t row2Y = cardY + (big ? 52 : 27);
  int16_t padL = mapX + (big ? 14 : 6);
  int16_t padR = mapX + mapW - (big ? 14 : 8);

  tft.setTextColor(ISS_TEXT_MUTED, ISS_CARD);
  tft.drawString("Over:", padL, row1Y, fnt);
  tft.setTextColor(TFT_WHITE, ISS_CARD);

  String regDisp = snap.overRegion;
  if (!big && aboveHorizon)
  {
    if (regDisp == "North America") regDisp = "N. America";
    else if (regDisp == "South America") regDisp = "S. America";
    else if (regDisp == "Atlantic Ocean") regDisp = "Atlantic";
    else if (regDisp == "Pacific Ocean") regDisp = "Pacific";
    else if (regDisp == "Indian Ocean") regDisp = "Indian Ocn";
  }
  tft.drawString(regDisp, padL + (big ? 74 : 36), row1Y, fnt);

  if (aboveHorizon)
  {
    String elSign = (elRounded > 0) ? "+" : "";
    String prefix = "Dir " + String(azRounded);
    String suffix = " (" + compassDir + ") " + elSign + String(elRounded);
    uint16_t lookCol = trulyVisible ? ISS_SUCCESS : TFT_GOLD;

    tft.setTextColor(lookCol, ISS_CARD);
    int sufW = tft.textWidth(suffix, fnt);
    int preW = tft.textWidth(prefix, fnt);
    int degGap = big ? 10 : 6;
    int sufX = padR - sufW - degGap;
    int preX = sufX - degGap - preW;

    tft.drawString(prefix, preX, row1Y, fnt);
    tft.drawCircle(preX + preW + (big ? 4 : 2), row1Y + (big ? 5 : 3), big ? 3 : 2, lookCol);
    tft.drawString(suffix, sufX, row1Y, fnt);
    tft.drawCircle(sufX + sufW + (big ? 4 : 2), row1Y + (big ? 5 : 3), big ? 3 : 2, lookCol);
  }

  tft.setTextColor(ISS_SUCCESS, ISS_CARD);
  String homeShort = String(gHomeWhere);
  if (!big && homeShort.length() > 8)
    homeShort = homeShort.substring(0, 8);
  tft.drawString(homeShort + ": " + String((int)roundf(homeDistKm)) + "km", padL, row2Y, fnt);

  tft.setTextDatum(TR_DATUM);
  if (hasCachedCoords)
  {
    tft.setTextColor(TFT_GOLD, ISS_CARD);
    String destShort = String(gWhere);
    if (!big && destShort.length() > 10)
      destShort = destShort.substring(0, 10);
    tft.drawString(destShort + ": " + String((int)roundf(abroadDistKm)) + "km", padR, row2Y, fnt);
  }
  else
  {
    tft.setTextColor(ISS_TEXT_MUTED, ISS_CARD);
    tft.drawString("Alt: " + String((int)roundf(snap.altKm)) + "km", padR, row2Y, fnt);
  }

  tft.setTextDatum(TL_DATUM);
}


extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;
extern void initSprites();
extern bool gWeatherEnabled;
extern void fetchDestinationWeather();

void openIssTrackerScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  drawModernHeader("ISS Tracker");

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 51);
  const int16_t focusX = big ? 20 : 10;
  const int16_t backW = big ? 160 : 86;
  const int16_t backX = DISP_W - backW - (big ? 20 : 10);
  const int16_t focusW = backX - focusX - (big ? 16 : 8);
  const int16_t btnY = footY + (big ? 12 : 8);
  const int16_t btnH = big ? 52 : 34;

  tft.setFreeFont(nullptr);
  tft.setTextFont(fnt);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(ISS_ACCENT, ISS_CARD);
  tft.drawString("NORAD 25544", DISP_W - 14, hdrH / 2, fnt);
  tft.setTextDatum(TL_DATUM);

  if ((!hasCachedCoords || !hasHomeCoords) && WiFi.status() == WL_CONNECTED)
  {
    fetchDestinationWeather();
  }

  tft.drawFastHLine(12, footY, DISP_W - 24, ISS_BORDER);

  String homeBtnLabel = String(gHomeWhere);
  bool focusAbroad = hasCachedCoords;
  drawModernButton(focusX, btnY, focusW, btnH,
                   focusAbroad ? (String(gWhere)) : homeBtnLabel,
                   ISS_CARD, ISS_BORDER, focusAbroad ? TFT_GOLD : ISS_SUCCESS);
  drawModernButton(backX, btnY, backW, btnH, "Back", ISS_ACCENT_DK, ISS_ACCENT, TFT_WHITE);

  renderIssScreen(focusAbroad);

  if (!gIssTaskActive)
  {
    gIssNeedsRedraw = false;
    gIssFirstLockBeep = false;
    gIssTaskShouldRun = true;
    gIssTaskActive = true;
    xTaskCreatePinnedToCore(issFetchTask, "issFetch", 8192, nullptr, 1, nullptr, 0);
  }
  else
  {
    gIssTaskShouldRun = true;
  }

  unsigned long lastToggleMs = 0;
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    if (gIssNeedsRedraw)
    {
      gIssNeedsRedraw = false;
      if (gIssFirstLockBeep)
      {
        gIssFirstLockBeep = false;
        LcarsAudio::beepConfirm();
      }
      renderIssScreen(focusAbroad);
    }

    unsigned long now = millis();
    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && (now - lastToggleMs >= 300UL))
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        gIssTaskShouldRun = false;
        break;
      }
      if ((tx >= focusX && tx <= (focusX + focusW) && ty >= btnY && ty <= (btnY + btnH)) ||
          (ty >= hdrH && ty <= footY))
      {
        lastToggleMs = now;
        if (hasCachedCoords)
        {
          focusAbroad = !focusAbroad;
          LcarsAudio::beepHigh();
          drawModernButton(focusX, btnY, focusW, btnH,
                           focusAbroad ? (String(gWhere)) : homeBtnLabel,
                           ISS_CARD, ISS_BORDER, focusAbroad ? TFT_GOLD : ISS_SUCCESS);
          renderIssScreen(focusAbroad);
        }
        else
        {
          LcarsAudio::beepAlert();
        }
      }
    }
    wasTouching = touching;
    delay(25);
  }

  gIssTaskShouldRun = false;
  unsigned long waitStart = millis();
  while (gIssTaskActive && (millis() - waitStart < 150UL))
  {
    delay(10);
  }

  initSprites();
}

