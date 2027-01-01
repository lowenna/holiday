extern volatile bool gAbortActiveSubScreen;
#include "nvs_config.h"
#include "planets.h"
#include "display_config.h"
#include "audio.h"
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <WiFi.h>
#include <WebServer.h>
#include <time.h>
#include <math.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;
extern char gWhere[];
extern char gHomeWhere[];
extern float cachedLat;
extern float cachedLon;
extern bool hasCachedCoords;
extern float homeLat;
extern float homeLon;
extern bool hasHomeCoords;
extern void initSprites();
extern void startBackgroundWeatherFetch();
extern long getEffectiveDestOffsetSec();

extern void drawModernHeader(const char *title, const char *badgeText = nullptr);
extern void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE);
extern bool getTouchPixel(uint16_t &x, uint16_t &y);


static constexpr uint16_t PL_BG         = 0x0000;
static constexpr uint16_t PL_CARD       = 0x18E3;
static constexpr uint16_t PL_CARD_ALT   = 0x10A2;
static constexpr uint16_t PL_BORDER     = 0x39E7;
static constexpr uint16_t PL_ACCENT     = 0x067F;
static constexpr uint16_t PL_ACCENT_DK  = 0x02B0;
static constexpr uint16_t PL_SUCCESS    = 0x07E8;
static constexpr uint16_t PL_TEXT_MUTED = 0x9CD3;

struct PlanetInfo
{
  const char *name;
  const char *shortName;
  uint16_t color;
  float azDeg;
  float elDeg;
  float sunSepDeg;
  String compass;
  bool aboveHorizon;
  bool nakedEyeOk;
  String nextRiseStr;
};

static float norm360(float deg)
{
  deg = fmodf(deg, 360.0f);
  if (deg < 0.0f) deg += 360.0f;
  return deg;
}

// Days since J2000.0 (2000-01-01 12:00 UTC = Unix epoch 946728000)
static double daysSinceJ2000(time_t utcSec)
{
  return ((double)utcSec - 946728000.0) / 86400.0;
}

// Compute heliocentric ecliptic XYZ (AU) from JPL low-precision elements
static void calcHelioXYZ(int idx, double d, float &hx, float &hy, float &hz)
{
  // 0=Earth, 1=Mercury, 2=Venus, 3=Mars, 4=Jupiter, 5=Saturn
  static const float a0[] = {1.00000018f, 0.38709927f, 0.72333566f, 1.52371034f, 5.20288700f, 9.53667594f};
  static const float e0[] = {0.01671123f, 0.20563593f, 0.00677672f, 0.09339410f, 0.04838624f, 0.05386179f};
  static const float i0[] = {-0.00001531f, 7.00497902f, 3.39467605f, 1.84969142f, 1.30439695f, 2.48599187f};
  static const float L0[] = {100.46457166f, 252.25032350f, 181.97909950f, -4.55343205f, 34.39644051f, 49.95424423f};
  static const float Ld[] = {0.98560912f, 4.09233445f, 1.60213034f, 0.52402068f, 0.08309121f, 0.03345965f};
  static const float w0[] = {102.93768193f, 77.45779628f, 131.60246718f, -23.94362959f, 14.72847983f, 92.59887831f};
  static const float O0[] = {0.0f, 48.33076593f, 76.67984255f, 49.55953891f, 100.47390909f, 113.66242448f};

  constexpr float DEG2RAD = 0.0174532925f;
  float a = a0[idx];
  float e = e0[idx];
  float inc = i0[idx] * DEG2RAD;
  float L = norm360(L0[idx] + Ld[idx] * (float)d);
  float wBar = w0[idx];
  float Om = O0[idx] * DEG2RAD;
  float w = (wBar - O0[idx]) * DEG2RAD;

  float M = norm360(L - wBar) * DEG2RAD;
  float E = M + e * sinf(M) * (1.0f + e * cosf(M));
  for (int it = 0; it < 3; it++)
  {
    E = E - (E - e * sinf(E) - M) / (1.0f - e * cosf(E));
  }

  float xp = a * (cosf(E) - e);
  float yp = a * sqrtf(max(0.0f, 1.0f - e * e)) * sinf(E);

  float cw = cosf(w), sw = sinf(w);
  float cO = cosf(Om), sO = sinf(Om);
  float ci = cosf(inc), si = sinf(inc);

  hx = (cw * cO - sw * sO * ci) * xp + (-sw * cO - cw * sO * ci) * yp;
  hy = (cw * sO + sw * cO * ci) * xp + (-sw * sO + cw * cO * ci) * yp;
  hz = (sw * si) * xp + (cw * si) * yp;
}

static void calcBodyAzEl(int planetIdx, float obsLatDeg, float obsLonDeg, time_t utcSec,
                         float &outAz, float &outEl, float &outSunSep)
{
  constexpr float DEG2RAD = 0.0174532925f;
  constexpr float RAD2DEG = 57.2957795f;
  double d = daysSinceJ2000(utcSec);

  float ex, ey, ez;
  calcHelioXYZ(0, d, ex, ey, ez);

  float gx, gy, gz;
  if (planetIdx == 0)
  {
    // Sun geocentric vector = -Earth
    gx = -ex; gy = -ey; gz = -ez;
  }
  else
  {
    float px, py, pz;
    calcHelioXYZ(planetIdx, d, px, py, pz);
    gx = px - ex; gy = py - ey; gz = pz - ez;
  }

  // Sun separation angle (elongation)
  if (planetIdx == 0)
  {
    outSunSep = 0.0f;
  }
  else
  {
    float dot = gx * (-ex) + gy * (-ey) + gz * (-ez);
    float m1 = sqrtf(gx * gx + gy * gy + gz * gz);
    float m2 = sqrtf(ex * ex + ey * ey + ez * ez);
    outSunSep = acosf(constrain(dot / max(0.0001f, m1 * m2), -1.0f, 1.0f)) * RAD2DEG;
  }

  // Ecliptic to Equatorial (obliquity 23.4393 deg)
  float eps = 23.4393f * DEG2RAD;
  float xEq = gx;
  float yEq = gy * cosf(eps) - gz * sinf(eps);
  float zEq = gy * sinf(eps) + gz * cosf(eps);

  float raDeg = norm360(atan2f(yEq, xEq) * RAD2DEG);
  float decRad = atan2f(zEq, sqrtf(xEq * xEq + yEq * yEq));

  // Local Sidereal Time
  float gmst = norm360(280.46061837f + 360.98564736629f * (float)d);
  float lstDeg = norm360(gmst + obsLonDeg);
  float haRad = norm360(lstDeg - raDeg) * DEG2RAD;

  float latRad = obsLatDeg * DEG2RAD;
  float sinEl = sinf(decRad) * sinf(latRad) + cosf(decRad) * cosf(latRad) * cosf(haRad);
  float elRad = asinf(constrain(sinEl, -1.0f, 1.0f));
  outEl = elRad * RAD2DEG;

  float yAz = -sinf(haRad) * cosf(decRad);
  float xAz = sinf(decRad) * cosf(latRad) - cosf(decRad) * sinf(latRad) * cosf(haRad);
  outAz = norm360(atan2f(yAz, xAz) * RAD2DEG);
}

static String azToCompass(float az)
{
  const char *dirs[] = {"N", "NNE", "NE", "ENE", "E", "ESE", "SE", "SSE",
                        "S", "SSW", "SW", "WSW", "W", "WNW", "NW", "NNW"};
  return String(dirs[((int)roundf(az / 22.5f)) % 16]);
}
static void calcMoonPhase(time_t utcSec, float &outPhase01, int &outIllumPct, const char *&outPhaseName)
{
  // Synodic period = 29.53058867 days; known New Moon: 2000-01-06 18:14 UTC (947182440)
  double days = ((double)utcSec - 947182440.0) / 86400.0;
  double cycles = days / 29.53058867;
  double frac = cycles - floor(cycles);
  if (frac < 0.0) frac += 1.0;

  outPhase01 = (float)frac;
  outIllumPct = (int)roundf((1.0f - cosf((float)(frac * 2.0 * PI))) * 50.0f);

  if (frac < 0.04 || frac >= 0.96) outPhaseName = "New Moon";
  else if (frac < 0.21) outPhaseName = "Wax Crescent";
  else if (frac < 0.29) outPhaseName = "First Quarter";
  else if (frac < 0.46) outPhaseName = "Wax Gibbous";
  else if (frac < 0.54) outPhaseName = "Full Moon";
  else if (frac < 0.71) outPhaseName = "Wan Gibbous";
  else if (frac < 0.79) outPhaseName = "Last Quarter";
  else outPhaseName = "Wan Crescent";
}

static void drawMoonGraphic(int16_t cx, int16_t cy, int16_t r, float phase01)
{
  tft.fillCircle(cx, cy, r, 0x2104); // Dark unlit disc
  tft.drawCircle(cx, cy, r, PL_BORDER);

  bool waxing = (phase01 < 0.5f);
  float termScale = cosf(phase01 * 2.0f * PI); // +1 at new, 0 at quarter, -1 at full

  for (int16_t dy = -r + 1; dy <= r - 1; dy++)
  {
    float halfW = sqrtf(max(0.0f, (float)(r * r - dy * dy)));
    float termX = halfW * termScale;
    int16_t x0, x1;
    if (waxing)
    {
      x0 = cx + (int16_t)roundf(termX);
      x1 = cx + (int16_t)roundf(halfW);
    }
    else
    {
      x0 = cx - (int16_t)roundf(halfW);
      x1 = cx - (int16_t)roundf(termX);
    }
    if (x1 >= x0)
    {
      tft.drawFastHLine(x0, cy + dy, x1 - x0 + 1, 0xFFDF);
    }
  }
}

static void renderPlanetsScreen(bool focusAbroad, int selectedIdx)
{
  float obsLat = (focusAbroad && hasCachedCoords) ? cachedLat : homeLat;
  float obsLon = (focusAbroad && hasCachedCoords) ? cachedLon : homeLon;
  time_t nowUtc = time(nullptr);

  float sunAz = 0.0f, sunEl = 0.0f, dummySep = 0.0f;
  calcBodyAzEl(0, obsLat, obsLon, nowUtc, sunAz, sunEl, dummySep);
  bool skyDark = (sunEl <= -4.0f);

  PlanetInfo planets[5] = {
    {"Mercury", "Me", 0xCE79, 0, 0, 0, "N", false, false, ""},
    {"Venus",   "Ve", 0xFFDF, 0, 0, 0, "N", false, false, ""},
    {"Mars",    "Ma", 0xFA03, 0, 0, 0, "N", false, false, ""},
    {"Jupiter", "Ju", TFT_GOLD, 0, 0, 0, "N", false, false, ""},
    {"Saturn",  "Sa", 0xFD4C, 0, 0, 0, "N", false, false, ""}
  };

  int visCount = 0;
  for (int i = 0; i < 5; i++)
  {
    calcBodyAzEl(i + 1, obsLat, obsLon, nowUtc, planets[i].azDeg, planets[i].elDeg, planets[i].sunSepDeg);
    planets[i].compass = azToCompass(planets[i].azDeg);
    planets[i].aboveHorizon = (planets[i].elDeg >= 3.0f);
    float minSep = (i == 0) ? 12.0f : 8.0f;
    planets[i].nakedEyeOk = planets[i].aboveHorizon && (planets[i].sunSepDeg >= minSep);
    if (planets[i].nakedEyeOk)
      visCount++;
  }

  int sel = constrain(selectedIdx, 0, 4);

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const uint8_t smFnt = big ? 2 : 1;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 51);
  const int16_t padX = big ? 20 : 10;
  const int16_t gap = big ? 16 : 6;
  const int16_t botCardH = big ? 92 : 46;
  const int16_t botCardY = footY - botCardH - (big ? 10 : 5);
  const int16_t topCardY = hdrH + (big ? 12 : 6);
  const int16_t topCardH = botCardY - topCardY - (big ? 12 : 5);
  const int16_t halfW = (DISP_W - (padX * 2) - gap) / 2;

  const int16_t radCardX = padX, radCardY = topCardY, radCardW = halfW, radCardH = topCardH;
  tft.fillRoundRect(radCardX, radCardY, radCardW, radCardH, 7, PL_CARD_ALT);
  tft.drawRoundRect(radCardX, radCardY, radCardW, radCardH, 7, PL_BORDER);

  const int16_t cx = radCardX + (radCardW / 2);
  const int16_t cy = radCardY + (radCardH / 2);
  const int16_t maxR = big ? 84 : 38;

  tft.drawCircle(cx, cy, maxR, PL_BORDER);
  tft.drawCircle(cx, cy, maxR / 2, 0x18E3);
  tft.drawFastHLine(cx - maxR, cy, maxR * 2, 0x18E3);
  tft.drawFastVLine(cx, cy - maxR, maxR * 2, 0x18E3);

  tft.setFreeFont(nullptr);
  tft.setTextFont(smFnt);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(PL_ACCENT, PL_CARD_ALT);
  int16_t cOff = big ? 12 : 6;
  tft.drawString("N", cx, cy - maxR - cOff + 1, smFnt);
  tft.setTextColor(PL_TEXT_MUTED, PL_CARD_ALT);
  tft.drawString("S", cx, cy + maxR + cOff, smFnt);
  tft.drawString("E", cx + maxR + cOff, cy, smFnt);
  tft.drawString("W", cx - maxR - cOff, cy, smFnt);

  for (int i = 0; i < 5; i++)
  {
    const PlanetInfo &p = planets[i];
    if (!p.nakedEyeOk)
      continue;

    float rFrac = constrain((90.0f - p.elDeg) / 90.0f, 0.0f, 1.0f);
    float rad = (p.azDeg - 90.0f) * 0.01745329f;
    int16_t px = cx + (int16_t)roundf(cosf(rad) * rFrac * (float)(maxR - 4));
    int16_t py = cy + (int16_t)roundf(sinf(rad) * rFrac * (float)(maxR - 4));

    if (i == sel)
    {
      tft.drawCircle(px, py, big ? 10 : 6, TFT_WHITE);
    }
    tft.fillCircle(px, py, big ? 5 : 3, p.color);
    tft.setTextColor(p.color, PL_CARD_ALT);
    tft.drawString(p.shortName, px + (big ? 14 : 8), py - (big ? 6 : 4), smFnt);
  }

  const int16_t infoX = padX + halfW + gap, infoY = topCardY, infoW = halfW, infoH = topCardH;
  tft.fillRoundRect(infoX, infoY, infoW, infoH, 7, PL_CARD);
  tft.drawRoundRect(infoX, infoY, infoW, infoH, 7, PL_BORDER);

  tft.setTextDatum(TL_DATUM);
  tft.setTextFont(fnt);
  tft.setTextColor(PL_TEXT_MUTED, PL_CARD);
  tft.drawString("Sky:", infoX + (big ? 16 : 8), infoY + (big ? 14 : 6), fnt);

  tft.setTextColor(skyDark ? PL_SUCCESS : TFT_GOLD, PL_CARD);
  tft.drawString(skyDark ? "Dark (Ideal)" : "Daylight", infoX + (big ? 74 : 38), infoY + (big ? 14 : 6), fnt);

  tft.setTextColor(PL_TEXT_MUTED, PL_CARD);
  tft.drawString("Visible:", infoX + (big ? 16 : 8), infoY + (big ? 52 : 25), fnt);
  tft.setTextColor(TFT_WHITE, PL_CARD);
  tft.drawString(String(visCount) + " of 5 planets", infoX + (big ? 114 : 58), infoY + (big ? 52 : 25), fnt);

  int16_t divY = infoY + (big ? 96 : 47);
  tft.drawFastHLine(infoX + 12, divY, infoW - 24, PL_BORDER);

  float moonPhase = 0.0f;
  int moonIllum = 0;
  const char *moonName = "";
  calcMoonPhase(nowUtc, moonPhase, moonIllum, moonName);

  int16_t moonR = big ? 28 : 14;
  int16_t moonY = divY + ((infoY + infoH - divY) / 2);
  drawMoonGraphic(infoX + (big ? 48 : 24), moonY, moonR, moonPhase);
  tft.setTextFont(smFnt);
  tft.setTextColor(TFT_WHITE, PL_CARD);
  tft.drawString(moonName, infoX + (big ? 94 : 46), moonY - (big ? 20 : 12), smFnt);
  tft.setTextColor(PL_ACCENT, PL_CARD);
  tft.drawString(String(moonIllum) + "% illuminated", infoX + (big ? 94 : 46), moonY + (big ? 4 : 2), smFnt);

  const PlanetInfo &sp = planets[sel];
  const int16_t bW = DISP_W - (padX * 2);
  tft.fillRoundRect(padX, botCardY, bW, botCardH, 7, PL_CARD);
  tft.drawRoundRect(padX, botCardY, bW, botCardH, 7, sp.nakedEyeOk ? PL_ACCENT_DK : PL_BORDER);

  int16_t r1Y = botCardY + (big ? 10 : 4);
  int16_t r2Y = botCardY + (big ? 50 : 24);
  tft.fillCircle(padX + (big ? 18 : 11), r1Y + (big ? 13 : 8), big ? 6 : 4, sp.color);
  tft.setTextFont(fnt);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(sp.color, PL_CARD);
  tft.drawString(sp.name, padX + (big ? 34 : 21), r1Y, fnt);

  int nameW = tft.textWidth(sp.name, fnt);
  tft.setTextFont(smFnt);
  tft.setTextColor(PL_TEXT_MUTED, PL_CARD);
  tft.drawString("(" + String(sel + 1) + "/5)", padX + (big ? 44 : 26) + nameW, r1Y + (big ? 6 : 4), smFnt);

  String stTxt = "BELOW HORIZON";
  uint16_t stCol = PL_TEXT_MUTED;
  if (sp.nakedEyeOk && skyDark)
  {
    stTxt = "VISIBLE NOW";
    stCol = PL_SUCCESS;
  }
  else if (sp.nakedEyeOk)
  {
    stTxt = "ABOVE HORIZON";
    stCol = TFT_GOLD;
  }
  else if (sp.aboveHorizon)
  {
    stTxt = "SUN GLARE";
    stCol = TFT_ORANGE;
  }

  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(stCol, PL_CARD);
  tft.drawString(stTxt, padX + bW - (big ? 16 : 8), r1Y + (big ? 6 : 2), smFnt);

  tft.setTextFont(fnt);
  if (sp.aboveHorizon)
  {
    int azR = ((int)roundf(sp.azDeg)) % 360;
    int elR = (int)roundf(sp.elDeg);
    String prefix = "Dir " + String(azR);
    String suffix = " (" + sp.compass + ") +" + String(elR);

    uint16_t dirCol = (sp.nakedEyeOk && skyDark) ? PL_SUCCESS : TFT_GOLD;
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(dirCol, PL_CARD);
    int preW = tft.textWidth(prefix, fnt);

    int16_t dx = padX + (big ? 16 : 8);
    tft.drawString(prefix, dx, r2Y, fnt);
    tft.drawCircle(dx + preW + (big ? 4 : 2), r2Y + (big ? 5 : 3), big ? 3 : 2, dirCol);
    int sufX = dx + preW + (big ? 10 : 6);
    tft.drawString(suffix, sufX, r2Y, fnt);
    int sufW = tft.textWidth(suffix, fnt);
    tft.drawCircle(sufX + sufW + (big ? 4 : 2), r2Y + (big ? 5 : 3), big ? 3 : 2, dirCol);
  }
  else
  {
    time_t riseUtc = 0;
    for (long dt = 900; dt <= 86400L; dt += 900)
    {
      float azF = 0, elF = 0, sepF = 0;
      calcBodyAzEl(sel + 1, obsLat, obsLon, nowUtc + dt, azF, elF, sepF);
      if (elF >= 5.0f)
      {
        riseUtc = nowUtc + dt;
        break;
      }
    }

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(PL_ACCENT, PL_CARD);
    int16_t dx = padX + (big ? 16 : 8);
    if (riseUtc > 0)
    {
      struct tm rTm;
      if (focusAbroad && hasCachedCoords)
      {
        time_t destEp = riseUtc + getEffectiveDestOffsetSec();
        gmtime_r(&destEp, &rTm);
      }
      else
      {
        time_t homeEp = getHomeLocalEpoch(riseUtc);
        gmtime_r(&homeEp, &rTm);
      }
      char tBuf[12];
      snprintf(tBuf, sizeof(tBuf), "%02d:%02d", rTm.tm_hour, rTm.tm_min);
      tft.drawString("Rises at " + String(tBuf), dx, r2Y, fnt);
    }
    else
    {
      tft.drawString("Below horizon 24h", dx, r2Y, fnt);
    }
  }

  const int16_t npW = big ? 156 : 84;
  const int16_t npH = big ? 36 : 21;
  const int16_t npX = padX + bW - npW - (big ? 12 : 6);
  const int16_t npY = r2Y - (big ? 4 : 3);
  tft.fillRoundRect(npX, npY, npW, npH, 5, PL_ACCENT_DK);
  tft.drawRoundRect(npX, npY, npW, npH, 5, PL_ACCENT);
  tft.setTextFont(smFnt);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, PL_ACCENT_DK);
  tft.drawString("Next planet", npX + (npW / 2), npY + (npH / 2), smFnt);
  tft.setTextDatum(TL_DATUM);
}

void openPlanetsTrackerScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  drawModernHeader("Planets & Moon");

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
  const int16_t botCardY = footY - (big ? 102 : 51);

  tft.fillRect(0, hdrH + 2, DISP_W, DISP_H - hdrH - 2, PL_BG);
#ifdef BOARD_WAVESHARE_43C
  tft.setFont(&fonts::DejaVu24);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(PL_ACCENT, PL_CARD);
  tft.drawString("Solar System", DISP_W - 14, hdrH / 2);
  tft.setFont(nullptr);
#else
  tft.setFreeFont(nullptr);
  tft.setTextFont(fnt);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(PL_ACCENT, PL_CARD);
  tft.drawString("Solar System", DISP_W - 14, hdrH / 2, fnt);
#endif
  tft.setTextDatum(TL_DATUM);

  if ((!hasCachedCoords || !hasHomeCoords) && WiFi.status() == WL_CONNECTED)
  {
    startBackgroundWeatherFetch();
  }

  tft.drawFastHLine(12, footY, DISP_W - 24, PL_BORDER);

  String homeBtnLabel = " " + String(gHomeWhere);
  bool focusAbroad = hasCachedCoords;

  int selectedIdx = 0;
  {
    float obsLat = (focusAbroad && hasCachedCoords) ? cachedLat : homeLat;
    float obsLon = (focusAbroad && hasCachedCoords) ? cachedLon : homeLon;
    time_t nowUtc = time(nullptr);
    float bestEl = -999.0f;
    for (int i = 0; i < 5; i++)
    {
      float az = 0, el = 0, sep = 0;
      calcBodyAzEl(i + 1, obsLat, obsLon, nowUtc, az, el, sep);
      float minSep = (i == 0) ? 12.0f : 8.0f;
      if (el >= 3.0f && sep >= minSep && el > bestEl)
      {
        bestEl = el;
        selectedIdx = i;
      }
    }
  }

  drawModernButton(focusX, btnY, focusW, btnH,
                   focusAbroad ? (String(gWhere)) : homeBtnLabel,
                   PL_CARD, PL_BORDER, focusAbroad ? TFT_GOLD : PL_SUCCESS);
  drawModernButton(backX, btnY, backW, btnH, "Back", PL_ACCENT_DK, PL_ACCENT, TFT_WHITE);

  renderPlanetsScreen(focusAbroad, selectedIdx);

  unsigned long lastRefreshMs = millis();
  unsigned long lastTapMs = 0;
  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    unsigned long now = millis();
    if (now - lastRefreshMs >= 30000UL)
    {
      lastRefreshMs = now;
      renderPlanetsScreen(focusAbroad, selectedIdx);
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && (now - lastTapMs >= 250UL))
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        break;
      }
      if (ty >= (botCardY - 2) && ty <= (footY - 2))
      {
        lastTapMs = now;
        selectedIdx = (selectedIdx + 1) % 5;
        LcarsAudio::beepConfirm();
        renderPlanetsScreen(focusAbroad, selectedIdx);
      }
      else if (tx >= focusX && tx <= (focusX + focusW) && ty >= btnY && ty <= (btnY + btnH))
      {
        lastTapMs = now;
        if (hasCachedCoords)
        {
          focusAbroad = !focusAbroad;
          LcarsAudio::beepHigh();
          drawModernButton(focusX, btnY, focusW, btnH,
                           focusAbroad ? (String(gWhere)) : homeBtnLabel,
                           PL_CARD, PL_BORDER, focusAbroad ? TFT_GOLD : PL_SUCCESS);
          renderPlanetsScreen(focusAbroad, selectedIdx);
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

  initSprites();
}

