#include "nvs_config.h"
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <WiFi.h>
#include <HTTPClient.h>
#include <time.h>
#include <array>
#include <Preferences.h>
#include "display_config.h"
#ifdef BOARD_WAVESHARE_43C
#include "NotoSansBold24Full.h"
#endif


extern TFT_eSPI tft;
extern TFT_eSprite countdownFgSprite;
extern char gWhere[];
extern char gHomeWhere[];
extern bool gWeatherEnabled;
extern bool gIslandPlusOne;
extern bool gRainAsPercent;
extern void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH);
extern void displaySSIDAndWhen();
extern void drawStaticBackgroundImage();
extern void drawWhere(bool isArrived);

int16_t WHERE_Y = 36;
int16_t WHERE_H = 26;

static constexpr int16_t WX_SCREEN_W = DISP_W;
static constexpr int16_t HOURLY_Y = (DISP_W >= 600) ? 156 : 86;
static constexpr int16_t HOURLY_H = (DISP_W >= 600) ? 132 : 61;

bool isForecastPillVisible = false;
unsigned long forecastPillShownMs = 0;
constexpr unsigned long FORECAST_PILL_MS = 2500UL;

String weatherTempStr = "";
String weatherCondStr = "";
long destUtcOffsetSec = 0;
bool hasDestUtcOffset = false;
float cachedLat = 0.0f;
float cachedLon = 0.0f;
bool hasCachedCoords = false;
bool weatherGeoFailed = false;
bool homeGeoFailed = false;

float homeLat = 51.3983f;
float homeLon = -0.0756f;
bool hasHomeCoords = false;

unsigned long lastWeatherFetchMs = 0;
unsigned long WEATHER_INTERVAL_MS = 1800000UL;

struct ForecastSlot
{
    String label;
    int tempC;
    int wmoCode;
    bool isDay;
    float precipMm;
    int precipProb;
    bool valid;
};

std::array<ForecastSlot, 24> hourlyForecast;
std::array<ForecastSlot, 16> dailyForecast;
int hourlyForecastCount = 0;
int dailyForecastCount = 0;
int forecastViewMode = 0;

// Page 1 Popup Metrics
int weatherFeelsLikeC = 0;
int weatherHumidityPct = 0;
int weatherWindKmh = 0;
int weatherWindDirDeg = 0;
float weatherUvMax = 0.0f;
String weatherSunriseStr = "--:--";
String weatherSunsetStr = "--:--";

// Page 2 Popup Metrics (Extended & Marine)
int weatherWindGustsKmh = 0;
int weatherCloudCoverPct = 0;
int weatherPressureHpa = 0;
float weatherSeaTempC = 0.0f;
float weatherWaveHeightM = 0.0f;
bool hasMarineData = false;

bool isWeatherPopupOpen = false;
int weatherPopupPage = 0; // 0 = Current & Sun, 1 = Marine & Atmosphere
unsigned long weatherPopupOpenedMs = 0;

String degToCompass(int deg)
{
    const char *dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    int idx = (int)roundf(((deg % 360) / 45.0f)) % 8;
    if (idx < 0) idx += 8;
    return String(dirs[idx]);
}

String calcDaylightDuration(const String &rise, const String &set)
{
    if (rise.length() < 5 || set.length() < 5 || rise.startsWith("--") || set.startsWith("--"))
        return "--h --m";
    int rMins = rise.substring(0, 2).toInt() * 60 + rise.substring(3, 5).toInt();
    int sMins = set.substring(0, 2).toInt() * 60 + set.substring(3, 5).toInt();
    int diff = sMins - rMins;
    if (diff < 0) diff += 1440;
    return String(diff / 60) + "h " + String(diff % 60) + "m";
}


String wmoCodeToText(int code, bool isDay)
{
    if (code == 0)
        return isDay ? "Sunny" : "Clear";
    if (code == 1)
        return isDay ? "Mainly Sunny" : "Mainly Clear";
    if (code <= 3)
        return "Partly Cloudy";
    if (code == 45 || code == 48)
        return "Foggy";
    if (code >= 51 && code <= 67)
        return "Rain";
    if (code >= 71 && code <= 77)
        return "Snow";
    if (code >= 80 && code <= 82)
        return "Showers";
    if (code >= 95)
        return "Thunder";
    return "Cloudy";
}

bool extractJsonNumber(const String &json, const String &key, float &outVal)
{
    String token = String(char(34)) + key + String(char(34)) + ":";
    int kPos = json.indexOf(token);
    if (kPos < 0)
        return false;
    int start = kPos + token.length();
    while (start < (int)json.length() && (json[start] == ' ' || json[start] == '['))
        start++;
    int end = start;
    while (end < (int)json.length() && (isdigit(json[end]) || json[end] == '.' || json[end] == '-'))
        end++;
    if (end <= start)
        return false;
    outVal = json.substring(start, end).toFloat();
    return true;
}

int extractJsonNumberArray(const String &json, const String &key, float *outArr, int maxCount)
{
    String token = String(char(34)) + key + String(char(34)) + ":[";
    int kPos = json.indexOf(token);
    if (kPos < 0)
        return 0;
    int pos = kPos + token.length();
    int endBracket = json.indexOf(']', pos);
    if (endBracket < 0)
        return 0;

    int count = 0;
    while (pos < endBracket && count < maxCount)
    {
        while (pos < endBracket && (json[pos] == ' ' || json[pos] == ','))
            pos++;
        int numEnd = pos;
        while (numEnd < endBracket && (isdigit(json[numEnd]) || json[numEnd] == '.' || json[numEnd] == '-'))
            numEnd++;
        if (numEnd > pos)
        {
            outArr[count++] = json.substring(pos, numEnd).toFloat();
            pos = numEnd;
        }
        else
        {
            break;
        }
    }
    return count;
}

int extractJsonHourArray(const String &json, const String &key, int *outHours, int maxCount)
{
    String token = String(char(34)) + key + String(char(34)) + ":[";
    int kPos = json.indexOf(token);
    if (kPos < 0)
        return 0;
    int pos = kPos + token.length();
    int endBracket = json.indexOf(']', pos);
    if (endBracket < 0)
        return 0;

    int count = 0;
    while (pos < endBracket && count < maxCount)
    {
        int tPos = json.indexOf('T', pos);
        if (tPos < 0 || tPos >= endBracket)
            break;
        outHours[count++] = json.substring(tPos + 1, tPos + 3).toInt();
        int nextQuote = json.indexOf(char(34), tPos);
        if (nextQuote < 0 || nextQuote >= endBracket)
            break;
        pos = nextQuote + 1;
    }
    return count;
}

// Parse 3-letter weekday names ("Mon", "Tue", ...) from ISO dates like "2026-11-16"
int extractJsonDayNameArray(const String &json, const String &key, String *outNames, int maxCount)
{
    const char *dayNames[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    String token = String(char(34)) + key + String(char(34)) + ":[";
    int kPos = json.indexOf(token);
    if (kPos < 0)
        return 0;
    int pos = kPos + token.length();
    int endBracket = json.indexOf(']', pos);
    if (endBracket < 0)
        return 0;

    int count = 0;
    while (pos < endBracket && count < maxCount)
    {
        int q1 = json.indexOf(char(34), pos);
        if (q1 < 0 || q1 >= endBracket)
            break;
        int q2 = json.indexOf(char(34), q1 + 1);
        if (q2 < 0 || q2 >= endBracket)
            break;

        String dateStr = json.substring(q1 + 1, q2); // YYYY-MM-DD
        if (dateStr.length() >= 10)
        {
            struct tm tmDate = {};
            tmDate.tm_year = dateStr.substring(0, 4).toInt() - 1900;
            tmDate.tm_mon = dateStr.substring(5, 7).toInt() - 1;
            tmDate.tm_mday = dateStr.substring(8, 10).toInt();
            tmDate.tm_hour = 12;
            mktime(&tmDate);
            int wday = constrain(tmDate.tm_wday, 0, 6);
            outNames[count++] = String(dayNames[wday]);
        }
        pos = q2 + 1;
    }
    return count;
}
String extractJsonFirstTimeHHMM(const String &json, const String &key, bool plusOneHour)
{
    String token = String(char(34)) + key + String(char(34)) + ":[";
    int kPos = json.indexOf(token);
    if (kPos < 0)
        return "--:--";
    int tPos = json.indexOf('T', kPos + token.length());
    if (tPos < 0 || tPos + 5 >= (int)json.length())
        return "--:--";

    int hr = json.substring(tPos + 1, tPos + 3).toInt();
    int mn = json.substring(tPos + 4, tPos + 6).toInt();
    if (plusOneHour)
    {
        hr = (hr + 1) % 24;
    }

    char buf[8];
    snprintf(buf, sizeof(buf), "%02d:%02d", hr, mn);
    return String(buf);
}

void drawMiniWeatherIcon(TFT_eSprite &spr, int cx, int cy, int code, bool isDay)
{
    if (code == 0 || code == 1)
    {
        if (isDay)
        {
            spr.fillCircle(cx, cy, 4, TFT_YELLOW);
            for (int a = 0; a < 360; a += 45)
            {
                float rad = a * 0.0174533f;
                int x1 = cx + (int)roundf(cosf(rad) * 5.5f);
                int y1 = cy + (int)roundf(sinf(rad) * 5.5f);
                int x2 = cx + (int)roundf(cosf(rad) * 7.2f);
                int y2 = cy + (int)roundf(sinf(rad) * 7.2f);
                spr.drawLine(x1, y1, x2, y2, TFT_GOLD);
            }
        }
        else
        {
            spr.fillCircle(cx, cy, 4, TFT_YELLOW);
            spr.fillCircle(cx + 2, cy - 1, 3, TFT_NAVY);
        }
        return;
    }

    if (code == 2)
    {
        if (isDay)
            spr.fillCircle(cx - 3, cy - 2, 3, TFT_YELLOW);
        else
            spr.fillCircle(cx - 3, cy - 2, 3, TFT_LIGHTGREY);
    }

    uint16_t cloudCol = (code >= 51) ? TFT_LIGHTGREY : TFT_WHITE;
    spr.fillCircle(cx - 3, cy + 1, 3, cloudCol);
    spr.fillCircle(cx + 1, cy - 1, 4, cloudCol);
    spr.fillCircle(cx + 4, cy + 1, 3, cloudCol);
    spr.fillRect(cx - 3, cy + 1, 8, 4, cloudCol);

    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82))
    {
        spr.drawLine(cx - 2, cy + 6, cx - 3, cy + 8, TFT_CYAN);
        spr.drawLine(cx + 1, cy + 6, cx, cy + 8, TFT_CYAN);
        spr.drawLine(cx + 4, cy + 6, cx + 3, cy + 8, TFT_CYAN);
    }
    else if (code >= 71 && code <= 77)
    {
        spr.drawPixel(cx - 2, cy + 7, TFT_WHITE);
        spr.drawPixel(cx + 1, cy + 8, TFT_WHITE);
        spr.drawPixel(cx + 4, cy + 7, TFT_WHITE);
    }
    else if (code >= 95)
    {
        spr.drawLine(cx + 1, cy + 5, cx - 1, cy + 7, TFT_YELLOW);
        spr.drawLine(cx - 1, cy + 7, cx + 2, cy + 7, TFT_YELLOW);
        spr.drawLine(cx + 2, cy + 7, cx, cy + 9, TFT_YELLOW);
    }
}


portMUX_TYPE gWeatherMux = portMUX_INITIALIZER_UNLOCKED;

float gWeatherRibbonScrollPx = 0.0f;
static float sWeatherVelPxPerMs = 0.0f;
static float sWeatherSnapTargetPx = -1.0f;
static unsigned long sWeatherLastTickMs = 0;
static bool sWeatherCacheDirty = true;

void invalidateWeatherRibbonCache()
{
    sWeatherCacheDirty = true;
}

void stopWeatherRibbonInertia()
{
    sWeatherVelPxPerMs = 0.0f;
    sWeatherSnapTargetPx = -1.0f;
    sWeatherLastTickMs = 0;
}

void releaseWeatherRibbonWithVelocity(float velPxPerMs)
{
    sWeatherVelPxPerMs = constrain(velPxPerMs, -3.2f, 3.2f);
    sWeatherSnapTargetPx = -1.0f;
    sWeatherLastTickMs = millis();
}

void drawHourlyForecastBar()
{
    if (!gWeatherEnabled)
        return;

    int hrCntSnap = 0, dyCntSnap = 0;
    std::array<ForecastSlot, 40> ribbon;
    int ribbonCount = 0;

    taskENTER_CRITICAL(&gWeatherMux);
    hrCntSnap = hourlyForecastCount;
    dyCntSnap = dailyForecastCount;
    for (int i = 0; i < hrCntSnap && i < 24 && ribbonCount < 40; i++)
    {
        if (hourlyForecast.at(i).valid) ribbon[ribbonCount++] = hourlyForecast.at(i);
    }
    for (int i = 0; i < dyCntSnap && i < 16 && ribbonCount < 40; i++)
    {
        if (dailyForecast.at(i).valid) ribbon[ribbonCount++] = dailyForecast.at(i);
    }
    taskEXIT_CRITICAL(&gWeatherMux);

    if (ribbonCount == 0)
        return;

    const bool bigWx = (DISP_W >= 600);
    const int16_t gapW = bigWx ? 8 : 0;
    const int16_t startX = bigWx ? 16 : 8;
    const int16_t slotW = bigWx ? ((WX_SCREEN_W - (startX * 2) - (gapW * 7)) / 8) : 38;
    const int16_t stepPx = slotW + gapW;
    const int16_t boxH = bigWx ? 124 : 51;
    const int16_t bandH = bigWx ? 72 : 31;

    float maxScrollPx = max(0.0f, (float)((ribbonCount - 8) * stepPx));
    if (!bigWx)
    {
        int pageStart = 0;
        if (forecastViewMode == 1) pageStart = 8;
        else if (forecastViewMode == 2) pageStart = 16;
        else if (forecastViewMode == 3) pageStart = min(hrCntSnap, 24);
        else if (forecastViewMode == 4) pageStart = min(hrCntSnap + 8, max(0, ribbonCount - 8));
        gWeatherRibbonScrollPx = (float)(pageStart * stepPx);
    }
    gWeatherRibbonScrollPx = constrain(gWeatherRibbonScrollPx, 0.0f, maxScrollPx);

#ifdef BOARD_WAVESHARE_43C
    if (bigWx)
    {
        static lgfx::LGFX_Sprite *sRibbonSpr = nullptr;
        static lgfx::LGFX_Sprite *sBgClearSpr = nullptr;
        static lgfx::LGFX_Sprite *sBgFrostSpr = nullptr;
        static lgfx::LGFX_Sprite *sViewSpr = nullptr;
        static int sCachedCount = -1;
        static bool sCachedRainPct = false;
        static String sCachedBgName = "";
        int totalStripW = ribbonCount * stepPx;

        if (!sRibbonSpr)
        {
            sRibbonSpr = new lgfx::LGFX_Sprite(&tft);
            sRibbonSpr->setPsram(true);
            sRibbonSpr->setColorDepth(16);
        }
        if (sRibbonSpr->width() != totalStripW || sRibbonSpr->height() != boxH)
        {
            sRibbonSpr->deleteSprite();
            sRibbonSpr->createSprite(totalStripW, boxH);
            sWeatherCacheDirty = true;
        }

        if (!sBgClearSpr)
        {
            sBgClearSpr = new lgfx::LGFX_Sprite(&tft);
            sBgClearSpr->setPsram(true);
            sBgClearSpr->setColorDepth(16);
            sBgClearSpr->createSprite(WX_SCREEN_W, HOURLY_H);
        }
        if (!sBgFrostSpr)
        {
            sBgFrostSpr = new lgfx::LGFX_Sprite(&tft);
            sBgFrostSpr->setPsram(true);
            sBgFrostSpr->setColorDepth(16);
            sBgFrostSpr->createSprite(WX_SCREEN_W, HOURLY_H);
        }
        if (!sViewSpr)
        {
            sViewSpr = new lgfx::LGFX_Sprite(&tft);
            sViewSpr->setPsram(true);
            sViewSpr->setColorDepth(16);
            sViewSpr->createSprite(WX_SCREEN_W, HOURLY_H);
        }

        extern char gBgSetting[48];
        String curBg = String(gBgSetting);
        if (sBgClearSpr->getBuffer() && sBgFrostSpr->getBuffer() && (sWeatherCacheDirty || sCachedBgName != curBg))
        {
            fillSpriteWithMaldivesSlice(*((TFT_eSprite *)sBgClearSpr), HOURLY_Y, HOURLY_H);
            sBgClearSpr->pushSprite(sBgFrostSpr, 0, 0);
            for (int16_t y = 0; y < boxH; y++)
            {
                for (int16_t x = 0; x < WX_SCREEN_W; x++)
                {
                    uint16_t p = sBgFrostSpr->readPixel(x, y);
                    sBgFrostSpr->drawPixel(x, y, tft.alphaBlend(135, 0x0008, p));
                }
            }
            sCachedBgName = curBg;
        }

        if (sRibbonSpr->getBuffer() && (sWeatherCacheDirty || sCachedCount != ribbonCount || sCachedRainPct != gRainAsPercent))
        {
            sRibbonSpr->fillSprite(TFT_BLACK);
            sRibbonSpr->loadFont(NotoSansBold24Full);
            for (int idx = 0; idx < ribbonCount; idx++)
            {
                const ForecastSlot &slot = ribbon.at(idx);
                if (!slot.valid) continue;
                bool isDailySlot = (idx >= hrCntSnap);
                uint16_t borderCol = isDailySlot ? TFT_GOLD : TFT_DARKCYAN;
                uint16_t labelCol = isDailySlot ? TFT_YELLOW : TFT_CYAN;
                int16_t sx = idx * stepPx;
                int16_t cx = sx + (slotW / 2);

                sRibbonSpr->drawRoundRect(sx + 1, 0, slotW - 2, boxH, 10, borderCol);
                sRibbonSpr->drawRoundRect(sx + 2, 1, slotW - 4, boxH - 2, 9, borderCol);

                sRibbonSpr->setTextDatum(TC_DATUM);
                sRibbonSpr->setTextColor(labelCol);
                sRibbonSpr->drawString(slot.label, cx, 6);

                int icx = cx, icy = 46;
                if (slot.wmoCode == 0 || slot.wmoCode == 1)
                {
                    if (slot.isDay)
                    {
                        sRibbonSpr->fillCircle(icx, icy, 8, TFT_YELLOW);
                        for (int a = 0; a < 360; a += 45)
                        {
                            float rad = a * 0.0174533f;
                            sRibbonSpr->drawLine(icx + (int)roundf(cosf(rad) * 11.0f), icy + (int)roundf(sinf(rad) * 11.0f),
                                                 icx + (int)roundf(cosf(rad) * 15.0f), icy + (int)roundf(sinf(rad) * 15.0f), TFT_GOLD);
                        }
                    }
                    else
                    {
                        sRibbonSpr->fillCircle(icx, icy, 8, TFT_YELLOW);
                        sRibbonSpr->fillCircle(icx + 4, icy - 2, 6, 0x0842);
                    }
                }
                else
                {
                    if (slot.wmoCode == 2) sRibbonSpr->fillCircle(icx - 6, icy - 4, 6, slot.isDay ? TFT_YELLOW : TFT_LIGHTGREY);
                    uint16_t cc = (slot.wmoCode >= 51) ? TFT_LIGHTGREY : TFT_WHITE;
                    sRibbonSpr->fillCircle(icx - 6, icy + 2, 6, cc);
                    sRibbonSpr->fillCircle(icx + 2, icy - 2, 8, cc);
                    sRibbonSpr->fillCircle(icx + 8, icy + 2, 6, cc);
                    sRibbonSpr->fillRect(icx - 6, icy + 2, 15, 8, cc);
                    if ((slot.wmoCode >= 51 && slot.wmoCode <= 67) || (slot.wmoCode >= 80 && slot.wmoCode <= 82))
                    {
                        sRibbonSpr->drawLine(icx - 4, icy + 12, icx - 6, icy + 17, TFT_CYAN);
                        sRibbonSpr->drawLine(icx + 2, icy + 12, icx, icy + 17, TFT_CYAN);
                        sRibbonSpr->drawLine(icx + 8, icy + 12, icx + 6, icy + 17, TFT_CYAN);
                    }
                }

                String tStr = String(slot.tempC);
                int tw = sRibbonSpr->textWidth(tStr);
                int tx = cx - ((tw + 7) / 2);
                int ty = 61;
                sRibbonSpr->setTextDatum(TL_DATUM);
                sRibbonSpr->setTextColor(TFT_WHITE);
                sRibbonSpr->drawString(tStr, tx, ty);
                sRibbonSpr->drawCircle(tx + tw + 5, ty + 5, 2, TFT_WHITE);

                sRibbonSpr->setTextDatum(TC_DATUM);
                int py = 87;
                if (gRainAsPercent && slot.precipProb >= 10)
                {
                    sRibbonSpr->setTextColor(TFT_CYAN);
                    sRibbonSpr->drawString(String(slot.precipProb) + "%", cx, py);
                }
                else if (!gRainAsPercent && slot.precipMm > 0.1f)
                {
                    int roundedMm = (int)roundf(slot.precipMm);
                    String pStr = (roundedMm >= 1) ? (String(roundedMm) + "mm") : "<1mm";
                    sRibbonSpr->setTextColor(TFT_CYAN);
                    sRibbonSpr->drawString(pStr, cx, py);
                }
            }
            sRibbonSpr->unloadFont();
            sCachedCount = ribbonCount;
            sCachedRainPct = gRainAsPercent;
            sWeatherCacheDirty = false;
        }

        uint16_t *dstBuf = (uint16_t *)sViewSpr->getBuffer();
        uint16_t *clearBuf = (uint16_t *)sBgClearSpr->getBuffer();
        uint16_t *frostBuf = (uint16_t *)sBgFrostSpr->getBuffer();
        if (dstBuf && clearBuf && frostBuf && sRibbonSpr->getBuffer())
        {
            memcpy(dstBuf, clearBuf, (size_t)WX_SCREEN_W * (size_t)HOURLY_H * sizeof(uint16_t));
            int scrollInt = (int)roundf(gWeatherRibbonScrollPx);
            int firstIdx = max(0, (int)floorf(gWeatherRibbonScrollPx / (float)stepPx));
            int lastIdx = min(ribbonCount - 1, firstIdx + 9);
            int visW = WX_SCREEN_W - (startX * 2);

            for (int idx = firstIdx; idx <= lastIdx; idx++)
            {
                int16_t sx = startX + (idx * stepPx) - scrollInt;
                int16_t cx0 = max((int16_t)startX, (int16_t)(sx + 2));
                int16_t cx1 = min((int16_t)(WX_SCREEN_W - startX), (int16_t)(sx + slotW - 2));
                int16_t copyW = cx1 - cx0;
                if (copyW > 0)
                {
                    for (int16_t y = 2; y < boxH - 2; y++)
                    {
                        size_t off = (size_t)y * (size_t)WX_SCREEN_W + (size_t)cx0;
                        memcpy(dstBuf + off, frostBuf + off, (size_t)copyW * sizeof(uint16_t));
                    }
                }
            }

            sViewSpr->setClipRect(startX, 0, visW, boxH);
            sRibbonSpr->pushSprite(sViewSpr, startX - scrollInt, 0, TFT_BLACK);
            sViewSpr->clearClipRect();

            if (maxScrollPx > 1.0f)
            {
                int16_t trackW = 280;
                int16_t trackX = (WX_SCREEN_W - trackW) / 2;
                int16_t barY = boxH + 4;
                sViewSpr->fillRoundRect(trackX, barY, trackW, 4, 2, 0x18E3);
                int16_t thumbW = max(36, (trackW * 8) / ribbonCount);
                int16_t thumbX = trackX + (int16_t)roundf((gWeatherRibbonScrollPx / maxScrollPx) * (float)(trackW - thumbW));
                bool inDays = ((firstIdx + 4) >= hrCntSnap);
                sViewSpr->fillRoundRect(thumbX, barY, thumbW, 4, 2, inDays ? TFT_GOLD : TFT_CYAN);
            }
            sViewSpr->pushSprite(0, HOURLY_Y);
            return;
        }
    }
#endif

    const uint8_t cardBgAlpha = 145;
    const uint8_t detailAlpha = 225;
    if (countdownFgSprite.width() != WX_SCREEN_W || countdownFgSprite.height() < bandH)
    {
        countdownFgSprite.deleteSprite();
        countdownFgSprite.setColorDepth(16);
        if (countdownFgSprite.createSprite(WX_SCREEN_W, bandH) == nullptr)
            return;
    }

    TFT_eSprite cardMask(&tft);
    cardMask.setColorDepth(16);
    if (cardMask.createSprite(slotW, boxH) == nullptr)
        return;

    int firstIdx = max(0, (int)floorf(gWeatherRibbonScrollPx / (float)stepPx));
    int lastIdx = min(ribbonCount - 1, firstIdx + 9);
    int scrollInt = (int)roundf(gWeatherRibbonScrollPx);

    for (int16_t yOff = 0; yOff < HOURLY_H; yOff += bandH)
    {
        int16_t curH = min((int16_t)bandH, (int16_t)(HOURLY_H - yOff));
        fillSpriteWithMaldivesSlice(countdownFgSprite, HOURLY_Y + yOff, curH);

        for (int idx = firstIdx; idx <= lastIdx; idx++)
        {
            const ForecastSlot &slot = ribbon.at(idx);
            if (!slot.valid) continue;

            bool isDailySlot = (idx >= hrCntSnap);
            uint16_t borderCol = isDailySlot ? TFT_GOLD : TFT_DARKCYAN;
            uint16_t labelCol = isDailySlot ? TFT_YELLOW : TFT_CYAN;

            cardMask.fillSprite(TFT_BLACK);
            cardMask.setTextDatum(TC_DATUM);
            cardMask.setTextFont(1);
            cardMask.setTextSize(1);

            int cx = slotW / 2;
            cardMask.fillRoundRect(1, 0, slotW - 2, boxH, 5, TFT_NAVY);
            cardMask.drawRoundRect(1, 0, slotW - 2, boxH, 5, borderCol);
            cardMask.setTextColor(labelCol, TFT_NAVY);
            cardMask.drawString(slot.label, cx, 2, 1);
            drawMiniWeatherIcon(cardMask, cx, 17, slot.wmoCode, slot.isDay);

            String tStr = String(slot.tempC);
            int tw = cardMask.textWidth(tStr, 1);
            int tx = cx - ((tw + 3) / 2);
            int ty = 28;
            cardMask.setTextDatum(TL_DATUM);
            cardMask.setTextColor(TFT_WHITE, TFT_NAVY);
            cardMask.drawString(tStr, tx, ty, 1);
            cardMask.drawCircle(tx + tw + 1, ty + 1, 1, TFT_WHITE);
            cardMask.setTextDatum(TC_DATUM);

            int py = 39;
            if (gRainAsPercent && slot.precipProb >= 10)
            {
                cardMask.setTextColor(TFT_CYAN, TFT_NAVY);
                cardMask.drawString(String(slot.precipProb) + "%", cx, py, 1);
            }
            else if (!gRainAsPercent && slot.precipMm > 0.1f)
            {
                int roundedMm = (int)roundf(slot.precipMm);
                String pStr = (roundedMm >= 1) ? (String(roundedMm) + "mm") : "<1mm";
                cardMask.setTextColor(TFT_CYAN, TFT_NAVY);
                cardMask.drawString(pStr, cx, py, 1);
            }

            int sx = startX + (idx * stepPx) - scrollInt;
            int16_t maxRow = min((int16_t)curH, (int16_t)(boxH - yOff));
            for (int16_t y = 0; y < maxRow; y++)
            {
                for (int16_t x = 0; x < slotW; x++)
                {
                    uint16_t fgPix = cardMask.readPixel(x, yOff + y);
                    if (fgPix != TFT_BLACK)
                    {
                        uint16_t bgPix = countdownFgSprite.readPixel(sx + x, y);
                        bool isCardFill = (fgPix <= 0x001F);
                        uint16_t blendSrc = isCardFill ? 0x0008 : fgPix;
                        uint8_t alpha = isCardFill ? cardBgAlpha : detailAlpha;
                        countdownFgSprite.drawPixel(sx + x, y, tft.alphaBlend(alpha, blendSrc, bgPix));
                    }
                }
            }
        }
        if (yOff > 0)
        {
            int totalPages = ((hrCntSnap + 7) / 8) + ((dyCntSnap + 7) / 8);
            if (totalPages > 1)
            {
                const int dotSpacing = 12;
                int startDotX = (WX_SCREEN_W / 2) - (((totalPages - 1) * dotSpacing) / 2);
                int16_t localDotY = (boxH + 5) - yOff;
                for (int p = 0; p < totalPages; p++)
                {
                    int dx = startDotX + (p * dotSpacing);
                    if (p == forecastViewMode) countdownFgSprite.fillCircle(dx, localDotY, 3, TFT_CYAN);
                    else { countdownFgSprite.fillCircle(dx, localDotY, 3, 0x0008); countdownFgSprite.drawCircle(dx, localDotY, 3, TFT_LIGHTGREY); }
                }
            }
        }
        countdownFgSprite.pushSprite(0, HOURLY_Y + yOff, 0, 0, WX_SCREEN_W, curH);
    }
    cardMask.deleteSprite();
}

void scrollWeatherRibbonByPx(float deltaPx, bool snapToSlot)
{
    int totalSlots = 0;
    taskENTER_CRITICAL(&gWeatherMux);
    totalSlots = min(24, hourlyForecastCount) + min(16, dailyForecastCount);
    taskEXIT_CRITICAL(&gWeatherMux);
    if (totalSlots <= 8) return;

    const int16_t gapW = 8;
    const int16_t startX = 16;
    const int16_t slotW = (WX_SCREEN_W - (startX * 2) - (gapW * 7)) / 8;
    const int16_t stepPx = slotW + gapW;
    float maxScrollPx = (float)((totalSlots - 8) * stepPx);

    gWeatherRibbonScrollPx = constrain(gWeatherRibbonScrollPx + deltaPx, 0.0f, maxScrollPx);
    if (snapToSlot)
    {
        int nearest = (int)roundf(gWeatherRibbonScrollPx / (float)stepPx);
        sWeatherSnapTargetPx = constrain((float)(nearest * stepPx), 0.0f, maxScrollPx);
        sWeatherLastTickMs = millis();
    }
    drawHourlyForecastBar();
}

bool tickWeatherRibbonInertia()
{
    if (fabsf(sWeatherVelPxPerMs) < 0.005f && sWeatherSnapTargetPx < 0.0f)
        return false;

    int totalSlots = 0;
    taskENTER_CRITICAL(&gWeatherMux);
    totalSlots = min(24, hourlyForecastCount) + min(16, dailyForecastCount);
    taskEXIT_CRITICAL(&gWeatherMux);
    if (totalSlots <= 8)
    {
        stopWeatherRibbonInertia();
        return false;
    }

    unsigned long now = millis();
    if (sWeatherLastTickMs == 0) sWeatherLastTickMs = now;
    unsigned long dt = constrain(now - sWeatherLastTickMs, 1UL, 40UL);
    sWeatherLastTickMs = now;

    const int16_t gapW = 8;
    const int16_t startX = 16;
    const int16_t slotW = (WX_SCREEN_W - (startX * 2) - (gapW * 7)) / 8;
    const int16_t stepPx = slotW + gapW;
    float maxScrollPx = (float)((totalSlots - 8) * stepPx);

    if (fabsf(sWeatherVelPxPerMs) >= 0.005f)
    {
        gWeatherRibbonScrollPx += sWeatherVelPxPerMs * (float)dt;
        if (gWeatherRibbonScrollPx <= 0.0f || gWeatherRibbonScrollPx >= maxScrollPx)
        {
            gWeatherRibbonScrollPx = constrain(gWeatherRibbonScrollPx, 0.0f, maxScrollPx);
            sWeatherVelPxPerMs = 0.0f;
        }
        else
        {
            sWeatherVelPxPerMs *= powf(0.945f, (float)dt / 8.0f);
        }

        if (fabsf(sWeatherVelPxPerMs) < 0.05f)
        {
            sWeatherVelPxPerMs = 0.0f;
            int nearest = (int)roundf(gWeatherRibbonScrollPx / (float)stepPx);
            sWeatherSnapTargetPx = constrain((float)(nearest * stepPx), 0.0f, maxScrollPx);
        }
        drawHourlyForecastBar();
        return true;
    }

    if (sWeatherSnapTargetPx >= 0.0f)
    {
        float diff = sWeatherSnapTargetPx - gWeatherRibbonScrollPx;
        if (fabsf(diff) <= 0.6f)
        {
            gWeatherRibbonScrollPx = sWeatherSnapTargetPx;
            sWeatherSnapTargetPx = -1.0f;
            drawHourlyForecastBar();
            return false;
        }
        gWeatherRibbonScrollPx += diff * min(1.0f, 0.24f * ((float)dt / 8.0f));
        drawHourlyForecastBar();
        return true;
    }

    return false;
}

void drawWeatherDetailPopup()
{
    // Shared Dark-Slate UI Palette
    constexpr uint16_t WX_CARD       = 0x18E3; // Elevated dark slate card
    constexpr uint16_t WX_CARD_ALT   = 0x10A2; // Recessed header/tile fill
    constexpr uint16_t WX_BORDER     = 0x39E7; // Crisp slate hairline border
    constexpr uint16_t WX_ACCENT     = 0x067F; // Modern sky-cyan accent
    constexpr uint16_t WX_ACCENT_DK  = 0x02B0; // Deep cyan border/fill
    constexpr uint16_t WX_SUCCESS    = 0x07E8; // Vibrant mint-green
    constexpr uint16_t WX_DANGER     = 0xF986; // Soft coral-red
    constexpr uint16_t WX_TEXT_MUTED = 0x9CD3; // Muted cool grey labels

    const bool big = (DISP_W >= 600);
    const uint8_t fnt = big ? 4 : 2;
    const uint8_t smFnt = big ? 2 : 1;
    const int16_t popW = big ? 680 : 292;
    const int16_t popH = big ? 344 : 172;
    const int16_t popX = (WX_SCREEN_W - popW) / 2;
    const int16_t popY = big ? 68 : 34;
    const int16_t hdrH = big ? 48 : 26;

    // 1. Elevated Dark-Slate Card Container
    tft.fillRoundRect(popX, popY, popW, popH, big ? 14 : 8, WX_CARD);
    tft.drawRoundRect(popX, popY, popW, popH, big ? 14 : 8, WX_ACCENT_DK);

    // 2. Unified Card Header Bar
    tft.fillRoundRect(popX + 1, popY + 1, popW - 2, hdrH, big ? 13 : 7, WX_CARD_ALT);
    tft.fillRect(popX + 1, popY + hdrH - 8, popW - 2, 9, WX_CARD_ALT);
    tft.drawFastHLine(popX + 1, popY + hdrH + 1, popW - 2, WX_BORDER);
    tft.fillRoundRect(popX + (big ? 14 : 8), popY + (big ? 11 : 6), big ? 6 : 4, big ? 26 : 15, 2, WX_ACCENT);

    tft.setFreeFont(nullptr);
    tft.setTextFont(fnt);
    tft.setTextSize(1);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_WHITE, WX_CARD_ALT);
    tft.drawString(String((getHolidayState(time(nullptr)) == HOLIDAY_ENDED && strlen(gHomeWhere) > 0) ? gHomeWhere : gWhere) + " Weather", popX + (big ? 30 : 18), popY + (hdrH / 2), fnt);

    // Page indicator dots on right of header (Page 1 / Page 2)
    int16_t dot1X = popX + popW - (big ? 44 : 26);
    int16_t dot2X = popX + popW - (big ? 22 : 14);
    int16_t dotY  = popY + (hdrH / 2);
    tft.fillCircle(dot1X, dotY, big ? 5 : 3, (weatherPopupPage == 0) ? WX_ACCENT : WX_BORDER);
    tft.fillCircle(dot2X, dotY, big ? 5 : 3, (weatherPopupPage == 1) ? WX_ACCENT : WX_BORDER);

    // 3. Centered Current Temp (with crisp degree circle) & Condition Summary
    String snapTemp, snapCond;
    taskENTER_CRITICAL(&gWeatherMux);
    snapTemp = weatherTempStr;
    snapCond = weatherCondStr;
    taskEXIT_CRITICAL(&gWeatherMux);

    String condOnly = snapCond;
    if (condOnly.startsWith("C "))
    {
        condOnly = condOnly.substring(2);
    }

    int tempW = tft.textWidth(snapTemp, fnt);
    String suffixStr = "C  " + condOnly;
    int sufW = tft.textWidth(suffixStr, fnt);
    int degGap = big ? 10 : 6;
    int totalW = tempW + degGap + sufW;
    int startX = popX + ((popW - totalW) / 2);
    int sumY = popY + (big ? 78 : 41);

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, WX_CARD);
    tft.drawString(snapTemp, startX, sumY, fnt);
    tft.drawCircle(startX + tempW + (big ? 4 : 2), sumY - (big ? 8 : 4), big ? 3 : 2, TFT_GOLD);
    tft.drawString(suffixStr, startX + tempW + degGap, sumY, fnt);

    tft.drawFastHLine(popX + (big ? 24 : 12), popY + (big ? 104 : 54), popW - (big ? 48 : 24), WX_BORDER);

    // 4. Two-Column Metric Grid
    tft.setTextDatum(TL_DATUM);
    const int16_t col1X = popX + (big ? 32 : 14);
    const int16_t col2X = popX + (popW / 2) + (big ? 24 : 6);
    int16_t rowY = popY + (big ? 122 : 62);
    const int16_t rowStep = big ? 52 : 26;

    tft.drawFastVLine(popX + (popW / 2), popY + (big ? 116 : 60), big ? 156 : 74, WX_BORDER);

    if (weatherPopupPage == 0)
    {
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Feels:", col1X, rowY, fnt);
        tft.setTextColor(TFT_WHITE, WX_CARD);
        String feelsStr = String(weatherFeelsLikeC);
        int16_t fOff = big ? 92 : 46;
        tft.drawString(feelsStr, col1X + fOff, rowY, fnt);
        int fw = tft.textWidth(feelsStr, fnt);
        tft.drawCircle(col1X + fOff + fw + (big ? 4 : 2), rowY + (big ? 5 : 3), big ? 3 : 2, TFT_WHITE);
        tft.drawString("C", col1X + fOff + fw + degGap, rowY, fnt);

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Humid:", col2X, rowY, fnt);
        tft.setTextColor(WX_ACCENT, WX_CARD);
        tft.drawString(String(weatherHumidityPct) + "%", col2X + (big ? 96 : 48), rowY, fnt);

        rowY += rowStep;
        int windMph = (int)roundf(weatherWindKmh * 0.621371f);
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Wind:", col1X, rowY, fnt);
        tft.setTextColor(TFT_WHITE, WX_CARD);
        tft.drawString(String(windMph) + "mph " + degToCompass(weatherWindDirDeg), col1X + (big ? 84 : 42), rowY, fnt);

        uint16_t uvCol = WX_SUCCESS;
        if (weatherUvMax >= 8.0f) uvCol = WX_DANGER;
        else if (weatherUvMax >= 6.0f) uvCol = TFT_ORANGE;
        else if (weatherUvMax >= 3.0f) uvCol = TFT_YELLOW;

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Max UV:", col2X, rowY, fnt);
        tft.setTextColor(uvCol, WX_CARD);
        tft.drawString(String(weatherUvMax, 1), col2X + (big ? 108 : 54), rowY, fnt);

        rowY += rowStep;
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Rise:", col1X, rowY, fnt);
        tft.setTextColor(TFT_GOLD, WX_CARD);
        tft.drawString(weatherSunriseStr, col1X + (big ? 92 : 46), rowY, fnt);

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Set:", col2X, rowY, fnt);
        tft.setTextColor(TFT_ORANGE, WX_CARD);
        tft.drawString(weatherSunsetStr, col2X + (big ? 96 : 48), rowY, fnt);

        tft.drawFastHLine(popX + (big ? 24 : 12), popY + popH - (big ? 40 : 22), popW - (big ? 48 : 24), WX_BORDER);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Tap for Marine & Sky details", popX + (popW / 2), popY + popH - (big ? 20 : 11), smFnt);
    }
    else
    {
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Sea:", col1X, rowY, fnt);
        tft.setTextColor(WX_ACCENT, WX_CARD);
        int16_t sOff = big ? 84 : 42;
        if (hasMarineData)
        {
            String seaStr = String(weatherSeaTempC, 1);
            tft.drawString(seaStr, col1X + sOff, rowY, fnt);
            int sw = tft.textWidth(seaStr, fnt);
            tft.drawCircle(col1X + sOff + sw + (big ? 4 : 2), rowY + (big ? 5 : 3), big ? 3 : 2, WX_ACCENT);
            tft.drawString("C", col1X + sOff + sw + degGap, rowY, fnt);
        }
        else
        {
            tft.drawString("N/A", col1X + sOff, rowY, fnt);
        }

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Waves:", col2X, rowY, fnt);
        tft.setTextColor(TFT_SKYBLUE, WX_CARD);
        tft.drawString(hasMarineData ? (String(weatherWaveHeightM, 1) + " m") : "N/A", col2X + (big ? 100 : 50), rowY, fnt);

        rowY += rowStep;
        int gustMph = (int)roundf(weatherWindGustsKmh * 0.621371f);
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Gusts:", col1X, rowY, fnt);
        tft.setTextColor(TFT_WHITE, WX_CARD);
        tft.drawString(String(gustMph) + " mph", col1X + (big ? 92 : 46), rowY, fnt);

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Cloud:", col2X, rowY, fnt);
        tft.setTextColor(TFT_WHITE, WX_CARD);
        tft.drawString(String(weatherCloudCoverPct) + "%", col2X + (big ? 100 : 50), rowY, fnt);

        rowY += rowStep;
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Press:", col1X, rowY, fnt);
        tft.setTextColor(WX_SUCCESS, WX_CARD);
        tft.drawString(String(weatherPressureHpa) + "hPa", col1X + (big ? 92 : 46), rowY, fnt);

        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Light:", col2X, rowY, fnt);
        tft.setTextColor(TFT_GOLD, WX_CARD);
        tft.drawString(calcDaylightDuration(weatherSunriseStr, weatherSunsetStr), col2X + (big ? 92 : 46), rowY, fnt);

        tft.drawFastHLine(popX + (big ? 24 : 12), popY + popH - (big ? 40 : 22), popW - (big ? 48 : 24), WX_BORDER);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(WX_TEXT_MUTED, WX_CARD);
        tft.drawString("Tap anywhere to close", popX + (popW / 2), popY + popH - (big ? 20 : 11), smFnt);
    }

    tft.setTextDatum(TL_DATUM);
}

void closeWeatherDetailPopup(bool isArrived)
{
    if (!isWeatherPopupOpen)
        return;

    isWeatherPopupOpen = false;
    weatherPopupPage = 0;
    tft.fillScreen(TFT_BLACK);
    drawStaticBackgroundImage();
#ifndef BOARD_WAVESHARE_43C
    displaySSIDAndWhen();
#endif
    drawWhere(isArrived);
    drawHourlyForecastBar();
#ifdef BOARD_WAVESHARE_43C
    extern void drawWaveshareTopAndBottomChrome();
    drawWaveshareTopAndBottomChrome();
#endif
}

void restoreForecastPillBackground()
{
    const int16_t stripY = HOURLY_Y + ((DISP_W >= 600) ? 140 : 51); // Just below the forecast boxes
    const int16_t stripH = 22;            // Covers y = 137..158 (well above COUNTDOWN_Y = 169)

    // Reuse pre-allocated 320x48 countdownFgSprite so background restore never allocates heap
    fillSpriteWithMaldivesSlice(countdownFgSprite, stripY, stripH);
    countdownFgSprite.pushSprite(0, stripY, 0, 0, WX_SCREEN_W, stripH);

    // Re-draw the forecast bar so the page indicator dots reappear cleanly
    drawHourlyForecastBar();
}

void hideForecastPill()
{
#ifdef BOARD_WAVESHARE_43C
    return;
#endif
    if (!isForecastPillVisible)
        return;

    isForecastPillVisible = false;
    restoreForecastPillBackground();
}

void showForecastPill()
{
    String label;
    uint16_t borderCol = TFT_DARKCYAN;
    uint16_t dotCol    = TFT_CYAN;

    if (forecastViewMode == 0)
    {
        label = "Next 8 Hours";
        borderCol = TFT_DARKCYAN;
        dotCol = TFT_CYAN;
    }
    else if (forecastViewMode == 1)
    {
        label = "+8 to 16 Hours";
        borderCol = TFT_BLUE;
        dotCol = TFT_SKYBLUE;
    }
    else if (forecastViewMode == 2)
    {
        label = "+16 to 24 Hours";
        borderCol = TFT_PURPLE;
        dotCol = TFT_MAGENTA;
    }
    else if (forecastViewMode == 3)
    {
        label = "Days 1-8";
        borderCol = TFT_GOLD;
        dotCol = TFT_YELLOW;
    }
    else
    {
        label = "Days 9-16";
        borderCol = TFT_DARKGREEN;
        dotCol = TFT_GREEN;
    }

    const int16_t stripY = HOURLY_Y + ((DISP_W >= 600) ? 140 : 51); // Just below the forecast boxes
    const int16_t stripH = 22;            // y = 137..158
    const int16_t pillY  = 1;             // screen y = 138..157 (overlays the page dots at y = 142)
    const int16_t pillH  = 20;

    // 1. Decode exact Maldives water slice behind the pill (covering the dots cleanly)
    TFT_eSprite bgSpr(&tft);
    bgSpr.setColorDepth(16);
    if (bgSpr.createSprite(WX_SCREEN_W, stripH) == nullptr)
        return;

    fillSpriteWithMaldivesSlice(bgSpr, stripY, stripH);

    // 2. Draw pill shape, border, accent dot & label onto 8-bit foreground mask
    TFT_eSprite fgSpr(&tft);
    fgSpr.setColorDepth(8);
    if (fgSpr.createSprite(WX_SCREEN_W, stripH) == nullptr)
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
    int16_t pillX = (WX_SCREEN_W - pillW) / 2;

    fgSpr.fillRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_NAVY);
    fgSpr.drawRoundRect(pillX, pillY, pillW, pillH, pillH / 2, borderCol);
    fgSpr.fillCircle(pillX + 10, pillY + (pillH / 2), 3, dotCol);

    fgSpr.setTextDatum(ML_DATUM);
    fgSpr.setTextColor(TFT_WHITE, TFT_NAVY);
    fgSpr.drawString(label, pillX + 18, pillY + (pillH / 2), 2);
    fgSpr.setTextDatum(TL_DATUM);

    // 3. Alpha-blend with matching lighter translucency (95)
    const uint8_t cardBgAlpha = 95;
    const uint8_t detailAlpha = 225;

    for (int16_t y = 0; y < stripH; y++)
    {
        for (int16_t x = 0; x < WX_SCREEN_W; x++)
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

    isForecastPillVisible = true;
    forecastPillShownMs = millis();
}

bool handleWeatherForecastTouch(uint16_t tx, uint16_t ty)
{
    int hrSnap = 0, dySnap = 0;
    bool hasTempSnap = false;
    taskENTER_CRITICAL(&gWeatherMux);
    hrSnap = hourlyForecastCount;
    dySnap = dailyForecastCount;
    hasTempSnap = (weatherTempStr.length() > 0);
    taskEXIT_CRITICAL(&gWeatherMux);
    if (!gWeatherEnabled || (hrSnap == 0 && dySnap == 0))
        return false;

    // 1. If popup is open: advance from Page 1 -> Page 2, then close on next tap
    if (isWeatherPopupOpen)
    {
        if (weatherPopupPage == 0)
        {
            weatherPopupPage = 1;
            weatherPopupOpenedMs = millis(); // Reset auto-close timer
            drawWeatherDetailPopup();
        }
        else
        {
            closeWeatherDetailPopup(getHolidayState(time(nullptr)) == HOLIDAY_ACTIVE);
        }
        return true;
    }

    // 2. Tapping the top current weather summary (or destination title on Waveshare) opens Page 1 of the detail popup
    const int16_t topMinY = (DISP_W >= 600) ? 44 : 0;
    const int16_t topMaxY = (DISP_W >= 600) ? 112 : 28;
    const int16_t topMinX = (DISP_W >= 600) ? 140 : 46;
    const int16_t topMaxX = DISP_W - ((DISP_W >= 600) ? 140 : 95);
    if (hasTempSnap && ty >= topMinY && ty <= topMaxY && tx >= topMinX && tx <= topMaxX)
    {
        isWeatherPopupOpen = true;
        weatherPopupPage = 0;
        weatherPopupOpenedMs = millis();
        drawWeatherDetailPopup();
        return true;
    }

    // 3. Tapping the 8-slot forecast bar cycles through the 5 forecast pages & shows pill
    const int16_t padX = (DISP_W >= 600) ? 16 : 8; if (tx >= padX && tx <= (DISP_W - padX) && ty >= HOURLY_Y && ty <= (HOURLY_Y + HOURLY_H))
    {
        for (int step = 0; step < 5; step++)
        {
            forecastViewMode = (forecastViewMode + 1) % 5;

            if (forecastViewMode == 0 && hourlyForecastCount > 0)
                break;
            if (forecastViewMode == 1 && hourlyForecastCount > 8)
                break;
            if (forecastViewMode == 2 && hourlyForecastCount > 16)
                break;
            if (forecastViewMode == 3 && dailyForecastCount > 0)
                break;
            if (forecastViewMode == 4 && dailyForecastCount > 8)
                break;
        }

        drawHourlyForecastBar();
        showForecastPill();
        return true;
    }
    return false;
}

void drawWeatherBadge()
{
    if (!gWeatherEnabled)
        return;

    if (weatherTempStr.length() == 0)
    {
        Serial.println("[WX] Have no weather text to draw");
        return;
    }
    static String sLastWxLog = ""; String curWxLog = weatherTempStr + "|" + weatherCondStr; if (curWxLog != sLastWxLog) { sLastWxLog = curWxLog; Serial.printf("[WX] Updating bottom weather & forecast bar: %s deg %s\\n", weatherTempStr.c_str(), weatherCondStr.c_str()); }

    displaySSIDAndWhen();
    drawHourlyForecastBar();
}

// Returns: 1 = found, 0 = API confirmed place does not exist, -1 = network/timeout error
int geocodePlaceName(WiFiClient &client, const char *placeName, float &outLat, float &outLon)
{
    String query = String(placeName);
    query.trim();
    if (query.length() == 0)
        return 0;

    String lowerQ = query;
    lowerQ.toLowerCase();
    if (lowerQ == "se25" || lowerQ == "croydon" || lowerQ == "london")
    {
        outLat = 51.3983f;
        outLon = -0.0756f;
        return 1;
    }

    query.replace(" ", "%20");
    HTTPClient http;
    http.useHTTP10(true);
    http.setReuse(false);
    http.setTimeout(4500);

    String geoUrl = String("http://") + "geocoding-api." + "open-meteo.com" +
                    "/v1/search?name=" + query + "&count=1&format=json";

    int result = -1;
    if (http.begin(client, geoUrl))
    {
        int code = http.GET();
        if (code == HTTP_CODE_OK)
        {
            String geoPayload = http.getString();
            if (extractJsonNumber(geoPayload, "latitude", outLat) &&
                extractJsonNumber(geoPayload, "longitude", outLon))
            {
                result = 1;
            }
            else if (geoPayload.indexOf("\"generationtime_ms\"") >= 0)
            {
                // Valid JSON response from Open-Meteo with no matching results
                result = 0;
            }
        }
        http.end();
    }
    return result;
}

volatile bool weatherFetchInProgress = false;
volatile bool weatherReadyToDraw = false;

static void loadCachedGeoFromNvs()
{
    Preferences geoPrefs;
    if (!geoPrefs.begin("geocode", true))
        return;

    if (!hasHomeCoords && strlen(gHomeWhere) > 0)
    {
        String savedHome = geoPrefs.getString("home_name", "");
        if (savedHome.equalsIgnoreCase(String(gHomeWhere)))
        {
            float lat = geoPrefs.getFloat("home_latitude", 999.0f);
            float lon = geoPrefs.getFloat("home_longitude", 999.0f);
            if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f)
            {
                homeLat = lat;
                homeLon = lon;
                hasHomeCoords = true;
                homeGeoFailed = false;
            }
        }
    }

    if (!hasCachedCoords && strlen(gWhere) > 0)
    {
        String savedDest = geoPrefs.getString("dest_name", "");
        if (savedDest.equalsIgnoreCase(String(gWhere)))
        {
            float lat = geoPrefs.getFloat("dest_latitude", 999.0f);
            float lon = geoPrefs.getFloat("dest_longitude", 999.0f);
            if (lat >= -90.0f && lat <= 90.0f && lon >= -180.0f && lon <= 180.0f)
            {
                cachedLat = lat;
                cachedLon = lon;
                hasCachedCoords = true;
                weatherGeoFailed = false;
            }
        }
    }

    geoPrefs.end();
}

void saveCachedGeoToNvs(bool isHome, const char *targetName, float lat, float lon)
{
  Preferences wxPrefs;
  wxPrefs.begin("geocode", false);
  if (isHome)
  {
    wxPrefs.putString("home_name", String(targetName));
    wxPrefs.putFloat("home_latitude", lat);
    wxPrefs.putFloat("home_longitude", lon);
  }
  else
  {
    wxPrefs.putString("dest_name", String(targetName));
    wxPrefs.putFloat("dest_latitude", lat);
    wxPrefs.putFloat("dest_longitude", lon);
  }
  wxPrefs.end();
}

void fetchDestinationWeather()
{
    extern volatile bool f1FetchInProgress;

    if (WiFi.status() != WL_CONNECTED)
    {
        Serial.println("[WX] WiFi not connected");
        return;
    }

    // Serialize network tasks so F1 TLS and Weather HTTP never collide on heap/sockets
    unsigned long waitF1Start = millis();
    while (f1FetchInProgress && (millis() - waitF1Start < 12000UL))
    {
        delay(100);
    }

    loadCachedGeoFromNvs();
    WiFiClient client;
    client.setTimeout(5000);

    // 1. Geocode Home City if needed (for ISS Tracker)
    if (!hasHomeCoords && strlen(gHomeWhere) > 0)
    {
        float tmpLat = 0.0f, tmpLon = 0.0f;
        int geoRes = geocodePlaceName(client, gHomeWhere, tmpLat, tmpLon);
        if (geoRes == 1)
        {
            homeLat = tmpLat;
            homeLon = tmpLon;
            hasHomeCoords = true;
            homeGeoFailed = false;
            saveCachedGeoToNvs(true, gHomeWhere, homeLat, homeLon);
            Serial.printf("[WX] Geocoded Home '%s' -> %.4f, %.4f\n", gHomeWhere, homeLat, homeLon);
        }
        else if (geoRes == 0)
        {
            homeGeoFailed = true;
            Serial.printf("[WX] Home not found: '%s'\n", gHomeWhere);
        }
        else
        {
            Serial.printf("[WX] Home geocode network timeout: '%s'\n", gHomeWhere);
        }
    }

    // 2. Geocode Destination (even if weather display is off, so ISS Tracker works)
    if (!hasCachedCoords)
    {
        float tmpLat = 0.0f, tmpLon = 0.0f;
        int geoRes = geocodePlaceName(client, gWhere, tmpLat, tmpLon);
        if (geoRes == 1)
        {
            cachedLat = tmpLat;
            cachedLon = tmpLon;
            hasCachedCoords = true;
            weatherGeoFailed = false;
            saveCachedGeoToNvs(false, gWhere, cachedLat, cachedLon);
            Serial.printf("[WX] Geocoded '%s' -> %.4f, %.4f\n", gWhere, cachedLat, cachedLon);
        }
        else if (geoRes == 0)
        {
            weatherGeoFailed = true;
            Serial.printf("[WX] Destination not found: '%s'\n", gWhere);
            return;
        }
        else
        {
            Serial.printf("[WX] Destination geocode network timeout: '%s'\n", gWhere);
            return;
        }
    }

    bool useHomeWx = (getHolidayState(time(nullptr)) == HOLIDAY_ENDED && hasHomeCoords);
    float wxLat = useHomeWx ? homeLat : cachedLat;
    float wxLon = useHomeWx ? homeLon : cachedLon;
    if (!gWeatherEnabled || (!useHomeWx && !hasCachedCoords))
        return;

    const char *hourlyRainField = gRainAsPercent ? "precipitation_probability" : "precipitation";
    const char *dailyRainField  = gRainAsPercent ? "precipitation_probability_max" : "precipitation_sum";

    String wxUrl = String("http://") + "api." + "open-meteo.com" +
                   "/v1/forecast?latitude=" + String(wxLat, 4) +
                   "&longitude=" + String(wxLon, 4) +
                   "&current=temperature_2m,apparent_temperature,relative_humidity_2m,wind_speed_10m,wind_direction_10m,wind_gusts_10m,cloud_cover,surface_pressure,weather_code,is_day" +
                   "&hourly=temperature_2m,weathercode,is_day," + String(hourlyRainField) + "&forecast_hours=25" +
                   "&daily=weathercode,temperature_2m_max," + String(dailyRainField) + ",uv_index_max,sunrise,sunset&forecast_days=16&timezone=auto";

    String wxPayload;
    bool gotForecast = false;

    for (int attempt = 1; attempt <= 2 && !gotForecast; attempt++)
    {
        if (attempt > 1)
        {
            Serial.println("[WX] Retrying forecast fetch...");
            delay(1500);
        }

        HTTPClient http;
        http.useHTTP10(true);
        http.setReuse(false);
        http.setTimeout(6000);

        Serial.printf("[WX] GET forecast attempt %d (freeHeap=%u, maxAlloc=%u)\n",
                      attempt, ESP.getFreeHeap(), ESP.getMaxAllocHeap());

        if (!http.begin(client, wxUrl))
        {
            Serial.println("[WX] http.begin() failed");
            continue;
        }

        int code = http.GET();
        if (code == HTTP_CODE_OK)
        {
            int contentLen = http.getSize();
            wxPayload = "";
            wxPayload.reserve((contentLen > 0 && contentLen < 24000) ? (contentLen + 64) : 14336);

            WiFiClient *stream = http.getStreamPtr();
            char buf[513];
            unsigned long lastDataMs = millis();
            while (stream && (http.connected() || stream->available() > 0))
            {
                int avail = stream->available();
                if (avail > 0)
                {
                    int n = stream->readBytes(buf, min(avail, 512));
                    if (n > 0)
                    {
                        buf[n] = '\0';
                        wxPayload += buf;
                        lastDataMs = millis();
                    }
                }
                else
                {
                    if (millis() - lastDataMs > 3000UL)
                        break;
                    delay(5);
                }
            }

            gotForecast = (wxPayload.indexOf("\"current\"") >= 0 && wxPayload.indexOf("\"daily\"") >= 0);
            Serial.printf("[WX] HTTP 200 len=%d valid=%d\n", wxPayload.length(), gotForecast ? 1 : 0);
        }
        else
        {
            Serial.printf("[WX] Forecast HTTP error: %d\n", code);
        }
        http.end();
        client.stop();
    }
        if (gotForecast)
    {
        float utcOff = 0.0f;
        if (extractJsonNumber(wxPayload, "utc_offset_seconds", utcOff))
        {
            if (useHomeWx) {
                gHomeUtcOffsetSec = (long)roundf(utcOff);
                hasHomeUtcOffset = true;
                Preferences gp;
                gp.begin("geocode", false);
                gp.putLong("home_utc_off", gHomeUtcOffsetSec);
                gp.end();
            } else {
                destUtcOffsetSec = (long)roundf(utcOff);
                hasDestUtcOffset = true;
            }
        }

        String curKey = String(char(34)) + "current" + String(char(34)) + ":{";
        int curIdx = wxPayload.indexOf(curKey);
        bool hasCurrent = false;
        String newTempStr = "";
        String baseCondText = "";

        if (curIdx >= 0)
        {
            String curSection = wxPayload.substring(curIdx);
            float tempC = 0.0f, wCode = 0.0f, isDayVal = 1.0f;
            float appTemp = 0.0f, hum = 0.0f, wind = 0.0f, wDir = 0.0f;
            float gusts = 0.0f, clouds = 0.0f, press = 0.0f;

            if (extractJsonNumber(curSection, "temperature_2m", tempC) &&
                extractJsonNumber(curSection, "weather_code", wCode))
            {
                extractJsonNumber(curSection, "is_day", isDayVal);
                bool isDay = ((int)roundf(isDayVal) == 1);

                newTempStr = String((int)roundf(tempC));
                baseCondText = wmoCodeToText((int)wCode, isDay);
                hasCurrent = true;
            }

            if (extractJsonNumber(curSection, "apparent_temperature", appTemp))
                weatherFeelsLikeC = (int)roundf(appTemp);
            if (extractJsonNumber(curSection, "relative_humidity_2m", hum))
                weatherHumidityPct = (int)roundf(hum);
            if (extractJsonNumber(curSection, "wind_speed_10m", wind))
                weatherWindKmh = (int)roundf(wind);
            if (extractJsonNumber(curSection, "wind_direction_10m", wDir))
                weatherWindDirDeg = (int)roundf(wDir);
            if (extractJsonNumber(curSection, "wind_gusts_10m", gusts))
                weatherWindGustsKmh = (int)roundf(gusts);
            if (extractJsonNumber(curSection, "cloud_cover", clouds))
                weatherCloudCoverPct = (int)roundf(clouds);
            if (extractJsonNumber(curSection, "surface_pressure", press))
                weatherPressureHpa = (int)roundf(press);
        }

        String hrKey = String(char(34)) + "hourly" + String(char(34)) + ":{";
        int hrIdx = wxPayload.indexOf(hrKey);
        if (hrIdx >= 0)
        {
            String hrSection = wxPayload.substring(hrIdx);
            std::array<int, 25> hours = {};
            std::array<float, 25> temps = {};
            std::array<float, 25> codes = {};
            std::array<float, 25> days = {};
            std::array<float, 25> rainVals = {};

            int nH = extractJsonHourArray(hrSection, "time", hours.data(), 25);
            int nT = extractJsonNumberArray(hrSection, "temperature_2m", temps.data(), 25);
            int nC = extractJsonNumberArray(hrSection, "weathercode", codes.data(), 25);
            int nD = extractJsonNumberArray(hrSection, "is_day", days.data(), 25);
            int nR = extractJsonNumberArray(hrSection, hourlyRainField, rainVals.data(), 25);

            int available = min(min(nH, nT), min(nC, nD));
            int startOffset = (available >= 25) ? 1 : 0;

            taskENTER_CRITICAL(&gWeatherMux);
            hourlyForecastCount = 0;
            for (int i = 0; i < 24; i++)
            {
                int src = i + startOffset;
                if (src < available)
                {
                    int hr = (hours.at(src) + (gIslandPlusOne ? 1 : 0)) % 24;
                    hourlyForecast.at(i).label = (hr < 10 ? "0" : "") + String(hr) + "h";
                    hourlyForecast.at(i).tempC = (int)roundf(temps.at(src));
                    hourlyForecast.at(i).wmoCode = (int)roundf(codes.at(src));
                    hourlyForecast.at(i).isDay = ((int)roundf(days.at(src)) == 1);
                    hourlyForecast.at(i).precipProb = (gRainAsPercent && src < nR) ? (int)roundf(rainVals.at(src)) : 0;
                    hourlyForecast.at(i).precipMm = (!gRainAsPercent && src < nR) ? rainVals.at(src) : 0.0f;
                    hourlyForecast.at(i).valid = true;
                    hourlyForecastCount++;
                }
                else
                {
                    hourlyForecast.at(i).valid = false;
                }
            }
            taskEXIT_CRITICAL(&gWeatherMux);
        }

        String dyKey = String(char(34)) + "daily" + String(char(34)) + ":{";
        int dyIdx = wxPayload.indexOf(dyKey);
        if (dyIdx >= 0)
        {
            String dySection = wxPayload.substring(dyIdx);
            std::array<String, 16> dayNames;
            std::array<float, 16> dCodes = {};
            std::array<float, 16> dTemps = {};
            std::array<float, 16> dRainVals = {};
            std::array<float, 16> dUv = {};

            int nN = extractJsonDayNameArray(dySection, "time", dayNames.data(), 16);
            int nC = extractJsonNumberArray(dySection, "weathercode", dCodes.data(), 16);
            int nT = extractJsonNumberArray(dySection, "temperature_2m_max", dTemps.data(), 16);
            int nR = extractJsonNumberArray(dySection, dailyRainField, dRainVals.data(), 16);
            int nU = extractJsonNumberArray(dySection, "uv_index_max", dUv.data(), 16);

            if (nU > 0)
                weatherUvMax = dUv.at(0);

            String newSunrise = extractJsonFirstTimeHHMM(dySection, "sunrise", gIslandPlusOne);
            String newSunset = extractJsonFirstTimeHHMM(dySection, "sunset", gIslandPlusOne);

            int available = min(nN, min(nC, nT));

            taskENTER_CRITICAL(&gWeatherMux);
            weatherSunriseStr = newSunrise;
            weatherSunsetStr = newSunset;
            dailyForecastCount = 0;

            for (int i = 0; i < 16; i++)
            {
                if (i < available)
                {
                    dailyForecast.at(i).label = dayNames.at(i);
                    dailyForecast.at(i).tempC = (int)roundf(dTemps.at(i));
                    dailyForecast.at(i).wmoCode = (int)roundf(dCodes.at(i));
                    dailyForecast.at(i).isDay = true;
                    dailyForecast.at(i).precipMm = (!gRainAsPercent && i < nR) ? dRainVals.at(i) : 0.0f;
                    dailyForecast.at(i).precipProb = (gRainAsPercent && i < nR) ? (int)roundf(dRainVals.at(i)) : 0;
                    dailyForecast.at(i).valid = true;
                    dailyForecastCount++;
                }
                else
                {
                    dailyForecast.at(i).valid = false;
                }
            }
            taskEXIT_CRITICAL(&gWeatherMux);
        }

        if (hasCurrent)
        {
            String newCondStr = "C " + baseCondText;
            taskENTER_CRITICAL(&gWeatherMux);
            weatherTempStr = newTempStr;
            weatherCondStr = newCondStr;
            taskEXIT_CRITICAL(&gWeatherMux);
            Serial.println("[WX] Updated destination weather: " + newTempStr + " deg " + newCondStr);
        }
    }

    wxPayload = String(); // Free forecast JSON buffer before marine request

    if (!gWeatherEnabled)
        return;

    HTTPClient http;
    http.useHTTP10(true);
    http.setReuse(false);
    http.setTimeout(5000);

    String marineUrl = String("http://") + "marine-api." + "open-meteo.com" +
                       "/v1/marine?latitude=" + String(wxLat, 4) +
                       "&longitude=" + String(wxLon, 4) +
                       "&current=sea_surface_temperature,wave_height";

    bool marineOk = false;
    if (http.begin(client, marineUrl))
    {
        int mCode = http.GET();
        if (mCode == HTTP_CODE_OK)
        {
            String mPayload = http.getString();

            String curKey = String(char(34)) + "current" + String(char(34)) + ":{";
            int curIdx = mPayload.indexOf(curKey);
            if (curIdx >= 0)
            {
                String curSec = mPayload.substring(curIdx);
                float seaT = 0.0f, waveH = 0.0f;
                if (extractJsonNumber(curSec, "sea_surface_temperature", seaT) &&
                    extractJsonNumber(curSec, "wave_height", waveH))
                {
                    weatherSeaTempC = seaT;
                    weatherWaveHeightM = waveH;
                    marineOk = true;
                    Serial.printf("[WX] Marine: Sea %.1f C, Waves %.1f m\n", weatherSeaTempC, weatherWaveHeightM);
                }
            }
        }
        else
        {
            Serial.printf("[WX] Marine HTTP error: %d\n", mCode);
        }
        http.end();
        client.stop();
    }
    if (!marineOk)
    {
        weatherSeaTempC = 0.0f;
        weatherWaveHeightM = 0.0f;
    }
    hasMarineData = marineOk;
}


static void weatherFetchTask(void *pvParameters)
{
    (void)pvParameters;
    fetchDestinationWeather();
    weatherReadyToDraw = true;
    weatherFetchInProgress = false;
    vTaskDelete(nullptr);
}

void startBackgroundWeatherFetch()
{
    if (weatherFetchInProgress || WiFi.status() != WL_CONNECTED)
        return;

    weatherFetchInProgress = true;
    BaseType_t ok = xTaskCreatePinnedToCore(
        weatherFetchTask,
        "wxFetch",
        6144,
        nullptr,
        1,
        nullptr,
        0);

    if (ok != pdPASS)
    {
        weatherFetchInProgress = false;
    }
}



