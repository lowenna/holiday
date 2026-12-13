#include "f1.h"
#include "audio.h"
#include <TFT_eSPI.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <Preferences.h>
#include <time.h>

// Shared globals & UI helpers from google-ai-main.cpp
extern TFT_eSPI tft;
extern WebServer otaServer;
extern Preferences prefs;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;
extern const char *MY_TZ;

extern void initSprites();
extern void drawModernHeader(const char *title);
extern void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h, const char *label,
                             uint16_t bg, uint16_t border, uint16_t textCol);
extern bool getTouchPixel(uint16_t &px, uint16_t &py);
extern void playBeep(uint16_t freq, uint16_t durationMs);
extern time_t utcTmToEpoch(struct tm *utcTm);

#define F1_BG          0x0841
#define F1_CARD        0x18E3
#define F1_CARD_ALT    0x10A2
#define F1_BORDER      0x2965
#define F1_ACCENT      0x067F
#define F1_DANGER      0xF986
#define F1_DANGER_DK   0x7800
#define F1_SUCCESS     0x2EEB
#define F1_SUCCESS_DK  0x1326
#define F1_TEXT_MUTED  0x8C71

bool gF1ModeEnabled = false;
volatile bool f1FetchInProgress = false;
volatile bool f1ReadyToDraw = false;

static portMUX_TYPE gF1Mux = portMUX_INITIALIZER_UNLOCKED;

static bool gHasF1Weekend = false;
static int gF1Season = 2026;
static int gF1Round = 0;
static String gF1RaceName = "";
static String gF1Locality = "";
static String gF1Country = "";
static F1SessionInfo gF1Sessions[5] = {};
static int gF1SessionCount = 0;

static F1DriverStanding gF1Drivers[10] = {};
static int gF1DriverCount = 0;

static F1ConstructorStanding gF1Constructors[10] = {};
static int gF1ConstructorCount = 0;

static F1RaceCalendarItem gF1Calendar[24] = {};
static int gF1CalendarCount = 0;

static uint16_t teamIdToColor(const char *teamId)
{
  String id = String(teamId);
  id.toLowerCase();
  if (id.indexOf("mclaren") >= 0)      return 0xFC00; // Papaya orange
  if (id.indexOf("ferrari") >= 0)      return 0xE804; // Ferrari red
  if (id.indexOf("red_bull") >= 0)     return 0x3399; // Red Bull cobalt
  if (id.indexOf("mercedes") >= 0)     return 0x279A; // Petronas teal
  if (id.indexOf("aston") >= 0)        return 0x1C8D; // Aston racing green
  if (id.indexOf("alpine") >= 0)       return 0xF9B6; // Alpine pink/blue
  if (id.indexOf("williams") >= 0)     return 0x04BF; // Williams blue
  if (id.indexOf("rb") >= 0 || id.indexOf("alphatauri") >= 0) return 0x54BF;
  if (id.indexOf("haas") >= 0)         return 0xDEDB; // Haas silver/white
  if (id.indexOf("sauber") >= 0 || id.indexOf("audi") >= 0) return 0x3FE6;
  if (id.indexOf("cadillac") >= 0)     return 0xFEA0; // Cadillac gold
  return F1_ACCENT;
}

static bool extractF1String(const String &json, const char *key, int startFrom, String &outVal, int *outEndPos = nullptr)
{
  String pat = String("\"") + key + "\":\"";
  int idx = json.indexOf(pat, startFrom);
  if (idx < 0)
    return false;
  int valStart = idx + pat.length();
  int valEnd = json.indexOf('\"', valStart);
  if (valEnd < 0)
    return false;
  outVal = json.substring(valStart, valEnd);
  if (outEndPos)
    *outEndPos = valEnd + 1;
  return true;
}

static time_t parseIsoDateTimeUtc(const String &dateStr, const String &timeStr)
{
  if (dateStr.length() < 10)
    return 0;
  struct tm t = {};
  t.tm_year = dateStr.substring(0, 4).toInt() - 1900;
  t.tm_mon  = dateStr.substring(5, 7).toInt() - 1;
  t.tm_mday = dateStr.substring(8, 10).toInt();
  if (timeStr.length() >= 5)
  {
    t.tm_hour = timeStr.substring(0, 2).toInt();
    t.tm_min  = timeStr.substring(3, 5).toInt();
    if (timeStr.length() >= 8)
      t.tm_sec = timeStr.substring(6, 8).toInt();
  }
  return utcTmToEpoch(&t);
}

static void formatEpochLocal(time_t epUtc, char *outBuf, size_t bufLen, bool includeDay)
{
  if (epUtc <= 0)
  {
    snprintf(outBuf, bufLen, "--:--");
    return;
  }
  struct tm localTm = {};
  localtime_r(&epUtc, &localTm);
  const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  if (includeDay)
  {
    snprintf(outBuf, bufLen, "%s %02d:%02d", days[constrain(localTm.tm_wday, 0, 6)],
             localTm.tm_hour, localTm.tm_min);
  }
  else
  {
    snprintf(outBuf, bufLen, "%02d:%02d", localTm.tm_hour, localTm.tm_min);
  }
}

static void formatDateShort(const String &dateStr, char *outBuf, size_t bufLen)
{
  if (dateStr.length() < 10)
  {
    snprintf(outBuf, bufLen, "-- ---");
    return;
  }
  const char *mons[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  int m = constrain(dateStr.substring(5, 7).toInt() - 1, 0, 11);
  int d = dateStr.substring(8, 10).toInt();
  snprintf(outBuf, bufLen, "%02d %s", d, mons[m]);
}
static bool fetchJolpicaUrl(WiFiClient &client, const char *path, String &outBody)
{
  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setTimeout(5000);

  String url = String("http://jolpi.ca") + path;
  if (!http.begin(client, url))
    return false;

  http.addHeader("User-Agent", "HolidayCountdownESP32/1.0");
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK)
  {
    outBody = http.getString();
    ok = (outBody.indexOf("\"MRData\"") >= 0);
  }
  http.end();
  return ok;
}

static void parseNextWeekendJson(const String &json)
{
  int racesIdx = json.indexOf("\"Races\":[");
  if (racesIdx < 0)
    return;

  String seasonStr, roundStr, raceName, locality, country;
  extractF1String(json, "season", racesIdx, seasonStr);
  extractF1String(json, "round", racesIdx, roundStr);
  extractF1String(json, "raceName", racesIdx, raceName);
  extractF1String(json, "locality", racesIdx, locality);
  extractF1String(json, "country", racesIdx, country);

  raceName.replace(" Grand Prix", " GP");

  F1SessionInfo tmpSessions[6] = {};
  int count = 0;

  auto parseSessionBlock = [&](const char *jsonKey, const char *shortLbl, const char *fullLbl) {
    String pat = String("\"") + jsonKey + "\":{";
    int idx = json.indexOf(pat, racesIdx);
    if (idx < 0 || count >= 6)
      return;
    int closeBrace = json.indexOf('}', idx);
    if (closeBrace < 0)
      return;
    String sub = json.substring(idx, closeBrace + 1);
    String dStr, tStr;
    if (extractF1String(sub, "date", 0, dStr))
    {
      extractF1String(sub, "time", 0, tStr);
      time_t ep = parseIsoDateTimeUtc(dStr, tStr);
      if (ep > 0)
      {
        strlcpy(tmpSessions[count].shortName, shortLbl, sizeof(tmpSessions[count].shortName));
        strlcpy(tmpSessions[count].fullName, fullLbl, sizeof(tmpSessions[count].fullName));
        tmpSessions[count].epochUtc = ep;
        tmpSessions[count].valid = true;
        count++;
      }
    }
  };

  parseSessionBlock("FirstPractice", "FP1", "Practice 1");
  parseSessionBlock("SecondPractice", "FP2", "Practice 2");
  parseSessionBlock("ThirdPractice", "FP3", "Practice 3");
  parseSessionBlock("SprintQualifying", "SQ", "Sprint Quali");
  parseSessionBlock("SprintShootout", "SQ", "Sprint Quali");
  parseSessionBlock("Sprint", "SPRINT", "Sprint Race");
  parseSessionBlock("Qualifying", "QUALI", "Qualifying");

  // Main Race date/time sits directly on the Race object (before FirstPractice)
  int fp1Pos = json.indexOf("\"FirstPractice\"", racesIdx);
  String raceHeader = (fp1Pos > racesIdx) ? json.substring(racesIdx, fp1Pos) : json.substring(racesIdx);
  String rDate, rTime;
  if (extractF1String(raceHeader, "date", 0, rDate))
  {
    extractF1String(raceHeader, "time", 0, rTime);
    time_t rEp = parseIsoDateTimeUtc(rDate, rTime);
    if (rEp > 0 && count < 6)
    {
      strlcpy(tmpSessions[count].shortName, "RACE", sizeof(tmpSessions[count].shortName));
      strlcpy(tmpSessions[count].fullName, "Grand Prix", sizeof(tmpSessions[count].fullName));
      tmpSessions[count].epochUtc = rEp;
      tmpSessions[count].valid = true;
      count++;
    }
  }

  // Sort sessions chronologically
  for (int i = 0; i < count - 1; i++)
  {
    for (int j = i + 1; j < count; j++)
    {
      if (tmpSessions[j].epochUtc < tmpSessions[i].epochUtc)
      {
        F1SessionInfo swapTmp = tmpSessions[i];
        tmpSessions[i] = tmpSessions[j];
        tmpSessions[j] = swapTmp;
      }
    }
  }

  if (count > 5)
    count = 5;

  taskENTER_CRITICAL(&gF1Mux);
  if (seasonStr.length() > 0)
    gF1Season = seasonStr.toInt();
  if (roundStr.length() > 0)
    gF1Round = roundStr.toInt();
  gF1RaceName = raceName;
  gF1Locality = locality;
  gF1Country = country;
  gF1SessionCount = count;
  for (int i = 0; i < 5; i++)
  {
    gF1Sessions[i] = (i < count) ? tmpSessions[i] : F1SessionInfo{};
  }
  gHasF1Weekend = (count > 0);
  taskEXIT_CRITICAL(&gF1Mux);
}

static void parseDriverStandingsJson(const String &json)
{
  int pos = json.indexOf("\"DriverStandings\":[");
  if (pos < 0)
    return;

  F1DriverStanding tmp[10] = {};
  int count = 0;

  while (count < 10)
  {
    int pIdx = json.indexOf("\"position\":\"", pos);
    if (pIdx < 0)
      break;

    String posStr, ptsStr, winsStr, codeStr, famStr, teamIdStr;
    int nextPos = pIdx;
    extractF1String(json, "position", pIdx, posStr, &nextPos);
    extractF1String(json, "points", pIdx, ptsStr);
    extractF1String(json, "wins", pIdx, winsStr);
    extractF1String(json, "code", pIdx, codeStr);
    extractF1String(json, "familyName", pIdx, famStr);
    extractF1String(json, "constructorId", pIdx, teamIdStr, &pos);

    tmp[count].pos = posStr.toInt();
    tmp[count].points = ptsStr.toInt();
    tmp[count].wins = winsStr.toInt();
    strlcpy(tmp[count].code, codeStr.c_str(), sizeof(tmp[count].code));
    strlcpy(tmp[count].name, famStr.c_str(), sizeof(tmp[count].name));
    strlcpy(tmp[count].teamId, teamIdStr.c_str(), sizeof(tmp[count].teamId));
    tmp[count].valid = true;
    count++;
  }

  if (count > 0)
  {
    taskENTER_CRITICAL(&gF1Mux);
    gF1DriverCount = count;
    for (int i = 0; i < 10; i++)
      gF1Drivers[i] = (i < count) ? tmp[i] : F1DriverStanding{};
    taskEXIT_CRITICAL(&gF1Mux);
  }
}

static void parseConstructorStandingsJson(const String &json)
{
  int pos = json.indexOf("\"ConstructorStandings\":[");
  if (pos < 0)
    return;

  F1ConstructorStanding tmp[10] = {};
  int count = 0;

  while (count < 10)
  {
    int pIdx = json.indexOf("\"position\":\"", pos);
    if (pIdx < 0)
      break;

    String posStr, ptsStr, winsStr, teamIdStr, nameStr;
    extractF1String(json, "position", pIdx, posStr);
    extractF1String(json, "points", pIdx, ptsStr);
    extractF1String(json, "wins", pIdx, winsStr);
    extractF1String(json, "constructorId", pIdx, teamIdStr);
    extractF1String(json, "name", pIdx, nameStr, &pos);

    tmp[count].pos = posStr.toInt();
    tmp[count].points = ptsStr.toInt();
    tmp[count].wins = winsStr.toInt();
    strlcpy(tmp[count].teamId, teamIdStr.c_str(), sizeof(tmp[count].teamId));
    strlcpy(tmp[count].name, nameStr.c_str(), sizeof(tmp[count].name));
    tmp[count].valid = true;
    count++;
  }

  if (count > 0)
  {
    taskENTER_CRITICAL(&gF1Mux);
    gF1ConstructorCount = count;
    for (int i = 0; i < 10; i++)
      gF1Constructors[i] = (i < count) ? tmp[i] : F1ConstructorStanding{};
    taskEXIT_CRITICAL(&gF1Mux);
  }
}

static void parseSeasonCalendarJson(const String &json)
{
  int pos = json.indexOf("\"Races\":[");
  if (pos < 0)
    return;

  time_t nowUtc = time(nullptr);
  F1RaceCalendarItem tmp[24] = {};
  int count = 0;

  while (count < 24)
  {
    int rIdx = json.indexOf("\"round\":\"", pos);
    if (rIdx < 0)
      break;

    int nextR = json.indexOf("\"round\":\"", rIdx + 10);
    String block = (nextR > rIdx) ? json.substring(rIdx, nextR) : json.substring(rIdx);
    pos = (nextR > rIdx) ? nextR : json.length();

    String roundStr, locStr, dateStr, timeStr;
    extractF1String(block, "round", 0, roundStr);
    extractF1String(block, "locality", 0, locStr);

    int fp1Idx = block.indexOf("\"FirstPractice\"");
    String head = (fp1Idx > 0) ? block.substring(0, fp1Idx) : block;
    extractF1String(head, "date", 0, dateStr);
    extractF1String(head, "time", 0, timeStr);

    time_t raceEp = parseIsoDateTimeUtc(dateStr, timeStr);
    // Keep races that haven't finished yet (allow 4h grace after start)
    if (raceEp > 0 && (nowUtc < 1700000000L || (raceEp + 14400L) >= nowUtc))
    {
      tmp[count].round = roundStr.toInt();
      strlcpy(tmp[count].locality, locStr.c_str(), sizeof(tmp[count].locality));
      formatDateShort(dateStr, tmp[count].dateShort, sizeof(tmp[count].dateShort));
      tmp[count].raceEpochUtc = raceEp;
      tmp[count].hasSprint = (block.indexOf("\"Sprint\"") >= 0);
      tmp[count].valid = true;
      count++;
    }
  }

  taskENTER_CRITICAL(&gF1Mux);
  gF1CalendarCount = count;
  for (int i = 0; i < 24; i++)
    gF1Calendar[i] = (i < count) ? tmp[i] : F1RaceCalendarItem{};
  taskEXIT_CRITICAL(&gF1Mux);
}

static bool gFetchFullF1Hub = false;

static void f1FetchTask(void *pvParameters)
{
  (void)pvParameters;
  if (WiFi.status() == WL_CONNECTED)
  {
    WiFiClient client;
    client.setTimeout(5000);
    String body;

    if (fetchJolpicaUrl(client, "current/next.json", body))
    {
      parseNextWeekendJson(body);
    }

    if (gFetchFullF1Hub)
    {
      if (fetchJolpicaUrl(client, "current/driverstandings.json?limit=10", body))
      {
        parseDriverStandingsJson(body);
      }
      if (fetchJolpicaUrl(client, "current/constructorstandings.json?limit=10", body))
      {
        parseConstructorStandingsJson(body);
      }
      if (fetchJolpicaUrl(client, "current.json", body))
      {
        parseSeasonCalendarJson(body);
      }
    }
  }

  f1ReadyToDraw = true;
  f1FetchInProgress = false;
  vTaskDelete(nullptr);
}

void startBackgroundF1Fetch(bool fetchStandingsAndCal)
{
  if (f1FetchInProgress || WiFi.status() != WL_CONNECTED)
    return;

  if (fetchStandingsAndCal)
    gFetchFullF1Hub = true;

  f1FetchInProgress = true;
  BaseType_t ok = xTaskCreatePinnedToCore(
      f1FetchTask,
      "f1Fetch",
      6144,
      nullptr,
      1,
      nullptr,
      0);

  if (ok != pdPASS)
  {
    f1FetchInProgress = false;
  }
}

bool getNextF1Session(F1SessionInfo &outSession, String &outGpTitle, String &outLocality, int &outRound, int &outSeason)
{
  time_t nowUtc = time(nullptr);
  bool found = false;

  taskENTER_CRITICAL(&gF1Mux);
  outGpTitle = gF1RaceName;
  outLocality = gF1Locality;
  outRound = gF1Round;
  outSeason = gF1Season;

  if (gHasF1Weekend && gF1SessionCount > 0)
  {
    for (int i = 0; i < gF1SessionCount; i++)
    {
      if (gF1Sessions[i].valid && gF1Sessions[i].epochUtc > nowUtc)
      {
        outSession = gF1Sessions[i];
        found = true;
        break;
      }
    }
    if (!found)
    {
      // Fallback to last session (Race) if weekend just finished
      outSession = gF1Sessions[gF1SessionCount - 1];
      found = outSession.valid;
    }
  }
  taskEXIT_CRITICAL(&gF1Mux);

  return found;
}

void drawF1WeekendStrip(int16_t stripY, int16_t stripH, time_t nowUtc)
{
  F1SessionInfo snap[5] = {};
  int count = 0;

  taskENTER_CRITICAL(&gF1Mux);
  count = gF1SessionCount;
  for (int i = 0; i < 5; i++)
    snap[i] = gF1Sessions[i];
  taskEXIT_CRITICAL(&gF1Mux);

  const int16_t marginX = 6;
  const int16_t gap = 4;
  const int16_t cardW = (320 - (marginX * 2) - (gap * 4)) / 5; // 58px each

  // Find index of next upcoming session
  int nextIdx = -1;
  for (int i = 0; i < count; i++)
  {
    if (snap[i].valid && snap[i].epochUtc > nowUtc)
    {
      nextIdx = i;
      break;
    }
  }

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);

  for (int i = 0; i < 5; i++)
  {
    int16_t cx = marginX + i * (cardW + gap);
    int16_t midX = cx + (cardW / 2);
    bool isNext = (i == nextIdx);
    bool isDone = (i < count && snap[i].valid && snap[i].epochUtc <= nowUtc && !isNext);

    uint16_t bgCol     = isNext ? 0x09AD : F1_CARD_ALT;
    uint16_t borderCol = isNext ? F1_ACCENT : (isDone ? F1_BORDER : 0x39E7);
    uint16_t titleCol  = isNext ? TFT_WHITE : (isDone ? F1_TEXT_MUTED : TFT_SILVER);

    tft.fillRoundRect(cx, stripY, cardW, stripH, 6, bgCol);
    tft.drawRoundRect(cx, stripY, cardW, stripH, 6, borderCol);

    if (i < count && snap[i].valid)
    {
      tft.setTextColor(titleCol, bgCol);
      tft.drawString(snap[i].shortName, midX, stripY + 13, 2);

      if (isNext)
      {
        tft.fillSmoothCircle(cx + cardW - 7, stripY + 7, 3, F1_SUCCESS, bgCol);
      }

      if (isDone)
      {
        tft.setTextColor(F1_TEXT_MUTED, bgCol);
        tft.drawString("Done", midX, stripY + 38, 2);
      }
      else
      {
        char dayTime[16];
        formatEpochLocal(snap[i].epochUtc, dayTime, sizeof(dayTime), true);
        String dtStr = String(dayTime);
        int sp = dtStr.indexOf(' ');
        String dPart = (sp > 0) ? dtStr.substring(0, sp) : dtStr;
        String tPart = (sp > 0) ? dtStr.substring(sp + 1) : "";

        tft.setTextColor(isNext ? TFT_GOLD : TFT_SILVER, bgCol);
        tft.drawString(dPart, midX, stripY + 30, 2);
        tft.setTextColor(isNext ? TFT_WHITE : F1_TEXT_MUTED, bgCol);
        tft.drawString(tPart, midX, stripY + 46, 2);
      }
    }
    else
    {
      tft.setTextColor(F1_TEXT_MUTED, bgCol);
      tft.drawString("--", midX, stripY + (stripH / 2), 2);
    }
  }

  tft.setTextDatum(TL_DATUM);
}

static void renderF1HubPage(int activeTab, int calPageOffset)
{
  tft.fillRect(0, 32, 320, 158, F1_BG);

  // 4-Tab Bar (y = 34..60)
  const char *tabNames[4] = {"Weekend", "Drivers", "Teams", "Calendar"};
  const int16_t tabX = 10, tabY = 34, tabGap = 4;
  const int16_t tabW = (300 - (tabGap * 3)) / 4; // 72px each
  const int16_t tabH = 26;

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);

  for (int t = 0; t < 4; t++)
  {
    int16_t tx = tabX + t * (tabW + tabGap);
    bool sel = (t == activeTab);
    uint16_t bg = sel ? 0x0A4F : F1_CARD;
    uint16_t bd = sel ? F1_ACCENT : F1_BORDER;
    uint16_t fg = sel ? TFT_WHITE : F1_TEXT_MUTED;
    tft.fillRoundRect(tx, tabY, tabW, tabH, 6, bg);
    tft.drawRoundRect(tx, tabY, tabW, tabH, 6, bd);
    tft.setTextColor(fg, bg);
    tft.drawString(tabNames[t], tx + (tabW / 2), tabY + (tabH / 2), 2);
  }

  // Main Content Card (y = 65..187)
  const int16_t cardX = 10, cardY = 65, cardW = 300, cardH = 122;
  tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, F1_CARD);
  tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, F1_BORDER);

  if (activeTab == 0)
  {
    // TAB 0: Weekend Schedule
    F1SessionInfo snap[5] = {};
    int count = 0;
    String gpName, locName;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1SessionCount;
    gpName = gF1RaceName;
    locName = gF1Locality;
    for (int i = 0; i < 5; i++)
      snap[i] = gF1Sessions[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading F1 schedule..." : "No schedule loaded", 160, cardY + 60, 2);
      tft.setTextDatum(TL_DATUM);
      return;
    }

    time_t nowUtc = time(nullptr);
    int nextIdx = -1;
    for (int i = 0; i < count; i++)
    {
      if (snap[i].valid && snap[i].epochUtc > nowUtc)
      {
        nextIdx = i;
        break;
      }
    }

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, F1_CARD);
    String titleLine = gpName + (locName.length() > 0 ? (" (" + locName + ")") : "");
    tft.drawString(titleLine, cardX + 10, cardY + 12, 2);

    for (int i = 0; i < count && i < 5; i++)
    {
      int16_t ry = cardY + 30 + (i * 19);
      bool isNext = (i == nextIdx);
      bool isDone = (snap[i].epochUtc <= nowUtc && !isNext);

      if (isNext)
      {
        tft.fillRoundRect(cardX + 6, ry - 8, cardW - 12, 17, 4, 0x0A4F);
      }

      uint16_t bg = isNext ? 0x0A4F : F1_CARD;
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(isNext ? TFT_WHITE : (isDone ? F1_TEXT_MUTED : TFT_SILVER), bg);
      tft.drawString(snap[i].fullName, cardX + 12, ry, 2);

      char dtBuf[18];
      formatEpochLocal(snap[i].epochUtc, dtBuf, sizeof(dtBuf), true);
      tft.drawString(dtBuf, cardX + 128, ry, 2);

      tft.setTextDatum(MC_DATUM);
      if (isNext)
      {
        tft.fillRoundRect(cardX + cardW - 58, ry - 7, 48, 15, 4, F1_SUCCESS);
        tft.setTextColor(TFT_BLACK, F1_SUCCESS);
        tft.drawString("NEXT", cardX + cardW - 34, ry, 2);
      }
      else if (isDone)
      {
        tft.setTextColor(F1_TEXT_MUTED, bg);
        tft.drawString("Done", cardX + cardW - 34, ry, 2);
      }
      else if (strcmp(snap[i].shortName, "RACE") == 0)
      {
        int16_t fx = cardX + cardW - 44;
        int16_t fy = ry - 5;
        for (int r = 0; r < 3; r++)
          for (int c = 0; c < 5; c++)
            tft.fillRect(fx + c * 3, fy + r * 3, 3, 3, ((r + c) % 2 == 0) ? TFT_WHITE : F1_CARD_ALT);
      }
    }
  }
  else if (activeTab == 1)
  {
    // TAB 1: Top 10 Drivers (2 columns of 5)
    F1DriverStanding snap[10] = {};
    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1DriverCount;
    for (int i = 0; i < 10; i++)
      snap[i] = gF1Drivers[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading Drivers..." : "No standings available", 160, cardY + 60, 2);
      tft.setTextDatum(TL_DATUM);
      return;
    }

    tft.drawFastVLine(160, cardY + 8, cardH - 16, F1_BORDER);
    for (int i = 0; i < count && i < 10; i++)
    {
      int col = i / 5;
      int row = i % 5;
      int16_t rx = cardX + 8 + (col * 148);
      int16_t ry = cardY + 15 + (row * 22);

      uint16_t tCol = teamIdToColor(snap[i].teamId);
      tft.fillRect(rx, ry - 6, 3, 13, tCol);

      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(String(snap[i].pos) + ".", rx + 7, ry, 2);

      const char *lbl = (strlen(snap[i].code) > 0) ? snap[i].code : snap[i].name;
      tft.setTextColor(TFT_WHITE, F1_CARD);
      tft.drawString(lbl, rx + 28, ry, 2);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, F1_CARD);
      tft.drawString(String(snap[i].points) + "p", rx + 138, ry, 2);
    }
  }
  else if (activeTab == 2)
  {
    // TAB 2: Top 10 Constructors (2 columns of 5)
    F1ConstructorStanding snap[10] = {};
    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1ConstructorCount;
    for (int i = 0; i < 10; i++)
      snap[i] = gF1Constructors[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading Teams..." : "No team standings", 160, cardY + 60, 2);
      tft.setTextDatum(TL_DATUM);
      return;
    }

    tft.drawFastVLine(160, cardY + 8, cardH - 16, F1_BORDER);
    for (int i = 0; i < count && i < 10; i++)
    {
      int col = i / 5;
      int row = i % 5;
      int16_t rx = cardX + 8 + (col * 148);
      int16_t ry = cardY + 15 + (row * 22);

      uint16_t tCol = teamIdToColor(snap[i].teamId);
      tft.fillRect(rx, ry - 6, 3, 13, tCol);

      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(String(snap[i].pos) + ".", rx + 7, ry, 2);

      String tName = String(snap[i].name);
      if (tName.length() > 10)
        tName = tName.substring(0, 10);
      tft.setTextColor(TFT_WHITE, F1_CARD);
      tft.drawString(tName, rx + 26, ry, 2);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, F1_CARD);
      tft.drawString(String(snap[i].points) + "p", rx + 138, ry, 2);
    }
  }
  else
  {
    // TAB 3: Remaining Season Calendar (10 races per page, tap card to page)
    F1RaceCalendarItem snap[24] = {};
    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1CalendarCount;
    for (int i = 0; i < 24; i++)
      snap[i] = gF1Calendar[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading Calendar..." : "Season complete", 160, cardY + 60, 2);
      tft.setTextDatum(TL_DATUM);
      return;
    }

    int startIdx = calPageOffset * 10;
    if (startIdx >= count)
      startIdx = 0;

    tft.drawFastVLine(160, cardY + 8, cardH - 16, F1_BORDER);
    for (int i = 0; i < 10 && (startIdx + i) < count; i++)
    {
      int idx = startIdx + i;
      int col = i / 5;
      int row = i % 5;
      int16_t rx = cardX + 8 + (col * 148);
      int16_t ry = cardY + 15 + (row * 22);

      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(idx == 0 ? F1_SUCCESS : F1_TEXT_MUTED, F1_CARD);
      tft.drawString("R" + String(snap[idx].round), rx, ry, 2);

      String loc = String(snap[idx].locality);
      if (loc.length() > 9)
        loc = loc.substring(0, 9);
      tft.setTextColor(idx == 0 ? TFT_WHITE : TFT_SILVER, F1_CARD);
      tft.drawString(loc, rx + 28, ry, 2);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(snap[idx].hasSprint ? F1_ACCENT : TFT_GOLD, F1_CARD);
      tft.drawString(snap[idx].dateShort, rx + 138, ry, 2);
    }
  }

  tft.setTextDatum(TL_DATUM);
}

void openF1HubScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  drawModernHeader("Formula 1");

  int roundNum = 0, seasonNum = 2026;
  taskENTER_CRITICAL(&gF1Mux);
  roundNum = gF1Round;
  seasonNum = gF1Season;
  taskEXIT_CRITICAL(&gF1Mux);

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(F1_ACCENT, F1_CARD);
  String badge = (roundNum > 0) ? ("R" + String(roundNum) + " | " + String(seasonNum)) : String(seasonNum);
  tft.drawString(badge, 310, 14, 2);
  tft.setTextDatum(TL_DATUM);

  // Trigger full background fetch (next weekend + standings + remaining calendar)
  startBackgroundF1Fetch(true);

  tft.drawFastHLine(10, 191, 300, F1_BORDER);
  const int16_t modeX = 10, modeW = 196;
  const int16_t backX = 216, backW = 94;
  const int16_t btnY = 197, btnH = 34;

  auto drawBottomModeBtn = [&]() {
    drawModernButton(modeX, btnY, modeW, btnH,
                     gF1ModeEnabled ? "Main: F1 Mode" : "Main: Holiday",
                     gF1ModeEnabled ? 0x0A4F : F1_CARD,
                     gF1ModeEnabled ? F1_ACCENT : F1_BORDER,
                     gF1ModeEnabled ? TFT_WHITE : TFT_GOLD);
  };

  drawBottomModeBtn();
  drawModernButton(backX, btnY, backW, btnH, "Back", F1_DANGER_DK, F1_DANGER, TFT_WHITE);

  int activeTab = 0;
  int calPage = 0;
  renderF1HubPage(activeTab, calPage);

  bool wasTouching = true;
  uint16_t tx, ty;

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    if (f1ReadyToDraw)
    {
      f1ReadyToDraw = false;
      int rNow = 0, sNow = 2026;
      taskENTER_CRITICAL(&gF1Mux);
      rNow = gF1Round;
      sNow = gF1Season;
      taskEXIT_CRITICAL(&gF1Mux);
      if (rNow > 0)
      {
        tft.fillRect(220, 4, 92, 20, F1_CARD);
        tft.setTextDatum(MR_DATUM);
        tft.setTextColor(F1_ACCENT, F1_CARD);
        tft.drawString("R" + String(rNow) + " | " + String(sNow), 310, 14, 2);
        tft.setTextDatum(TL_DATUM);
      }
      renderF1HubPage(activeTab, calPage);
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      if (tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + btnH))
      {
        LcarsAudio::beepLow();
        break;
      }
      else if (tx >= modeX && tx <= (modeX + modeW) && ty >= btnY && ty <= (btnY + btnH))
      {
        gF1ModeEnabled = !gF1ModeEnabled;
        prefs.begin("hol", false);
        prefs.putBool("f1mode", gF1ModeEnabled);
        prefs.end();
        drawBottomModeBtn();
        LcarsAudio::beepConfirm();
      }
      else if (ty >= 34 && ty <= 60)
      {
        int newTab = constrain((tx - 10) / 76, 0, 3);
        if (newTab != activeTab)
        {
          activeTab = newTab;
          calPage = 0;
          LcarsAudio::beepHigh();
          renderF1HubPage(activeTab, calPage);
        }
      }
      else if (activeTab == 3 && ty >= 65 && ty <= 187)
      {
        int totalRaces = 0;
        taskENTER_CRITICAL(&gF1Mux);
        totalRaces = gF1CalendarCount;
        taskEXIT_CRITICAL(&gF1Mux);
        if (totalRaces > 10)
        {
          calPage = (calPage + 1) % ((totalRaces + 9) / 10);
          LcarsAudio::beepHigh();
          renderF1HubPage(activeTab, calPage);
        }
      }
    }
    wasTouching = touching;
    delay(25);
  }

  initSprites();
}
