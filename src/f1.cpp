#include "f1.h"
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
#include <Preferences.h>
#include <time.h>
#include <WiFiClientSecure.h>
#include "gpiopins.h"

// Shared globals & UI helpers from google-ai-main.cpp
extern TFT_eSPI tft;
extern WebServer otaServer;
extern Preferences prefs;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;
extern const char *MY_TZ;

extern void initSprites();
extern void drawModernHeader(const char *title, const char *badgeText = nullptr);
extern void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                             const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE);
extern bool getTouchPixel(uint16_t &px, uint16_t &py);
extern void playBeep(uint16_t freq, uint16_t durationMs);
extern time_t utcTmToEpoch(const struct tm &t);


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
#define F1_SLATE_BG    0x18E3  // Matte dark charcoal-grey canvas

bool gF1ModeEnabled = false;
volatile bool f1FetchInProgress = false;
volatile bool f1ReadyToDraw = false;
static volatile bool gFetchFullF1Hub = false;

static portMUX_TYPE gF1Mux = portMUX_INITIALIZER_UNLOCKED;

static bool gHasF1Weekend = false;
static int gF1Season = 2026;
static int gF1Round = 0;
static String gF1RaceName = "";
static String gF1Locality = "";
static String gF1Country = "";
static String gF1CircuitName = "";
static F1SessionInfo gF1Sessions[5] = {};
static int gF1SessionCount = 0;

static F1DriverStanding gF1Drivers[10] = {};
static int gF1DriverCount = 0;

static F1ConstructorStanding gF1Constructors[10] = {};
static int gF1ConstructorCount = 0;

static constexpr int MAX_F1_CALENDAR = 48;
static F1RaceCalendarItem gF1Calendar[MAX_F1_CALENDAR] = {};
static int gF1CalendarCount = 0;
int gSelectedF1Round = -1; // -1 = auto-track next upcoming round; 0..23 = user-browsed round index


static constexpr int MAX_F1_RESULTS = 24;
static constexpr int MAX_CACHED_RESULT_ROUNDS = 24;

struct F1CachedRoundResults
{
  int season;
  int round;
  int count;
  F1RaceResultItem items[MAX_F1_RESULTS];
};

static F1CachedRoundResults gF1ResultsCache[MAX_CACHED_RESULT_ROUNDS] = {};
static int gF1ResultsCacheCount = 0;
static volatile int gReqResultsSeason = 0;
static volatile int gReqResultsRound = 0;
volatile bool gF1MainScreenDrawn = false;

static int findCachedRoundResultsIdx(int seasonYear, int roundNum)
{
  for (int i = 0; i < gF1ResultsCacheCount; i++)
  {
    if (gF1ResultsCache[i].season == seasonYear && gF1ResultsCache[i].round == roundNum && gF1ResultsCache[i].count > 0)
      return i;
  }
  return -1;
}
static void storeCachedRoundResults(int seasonYear, int roundNum, const F1RaceResultItem *items, int count)
{
  if (seasonYear <= 0 || roundNum <= 0 || count <= 0 || !items)
    return;

  int slot = findCachedRoundResultsIdx(seasonYear, roundNum);
  if (slot >= 0 && items[0].pos > 1)
  {
    // Continuation of a race split across Jolpica pagination boundaries: append after existing rows
    int existingCount = gF1ResultsCache[slot].count;
    for (int i = 0; i < count && existingCount < MAX_F1_RESULTS; i++)
    {
      if (items[i].pos > existingCount)
      {
        gF1ResultsCache[slot].items[existingCount++] = items[i];
      }
    }
    gF1ResultsCache[slot].count = existingCount;
    return;
  }

  if (slot < 0)
  {
    if (gF1ResultsCacheCount < MAX_CACHED_RESULT_ROUNDS)
    {
      slot = gF1ResultsCacheCount++;
    }
    else
    {
      for (int i = 1; i < MAX_CACHED_RESULT_ROUNDS; i++)
        gF1ResultsCache[i - 1] = gF1ResultsCache[i];
      slot = MAX_CACHED_RESULT_ROUNDS - 1;
    }
  }

  gF1ResultsCache[slot].season = seasonYear;
  gF1ResultsCache[slot].round = roundNum;
  gF1ResultsCache[slot].count = min(count, MAX_F1_RESULTS);
  for (int i = 0; i < MAX_F1_RESULTS; i++)
  {
    gF1ResultsCache[slot].items[i] = (i < count) ? items[i] : F1RaceResultItem{};
  }
}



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
  String pat = String("\"") + key + "\"";
  int idx = json.indexOf(pat, startFrom);
  if (idx < 0)
    return false;
  int colonPos = json.indexOf(':', idx + pat.length());
  if (colonPos < 0)
    return false;
  int valStart = json.indexOf('\"', colonPos + 1);
  if (valStart < 0)
    return false;
  valStart++; // move past opening quote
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
  return utcTmToEpoch(t);
}


// Shared holiday/timezone state from google-ai-main.cpp
extern time_t rawhol;
extern bool hasDestUtcOffset;
extern bool gIslandPlusOne;
extern long getEffectiveDestOffsetSec();



static bool isCurrentlyOnHoliday(time_t nowUtc)
{
  return (rawhol > 0 && nowUtc >= rawhol);
}

static void getActiveF1Tm(time_t epochUtc, struct tm &outTm)
{
  if (isCurrentlyOnHoliday(time(nullptr)) && hasDestUtcOffset)
  {
    time_t destEp = epochUtc + getEffectiveDestOffsetSec();
    gmtime_r(&destEp, &outTm);
  }
  else
  {
    localtime_r(&epochUtc, &outTm);
  }
}

static void formatEpochLocal(time_t epUtc, char *outBuf, size_t bufLen, bool includeDay, bool includeDate = false)
{
  if (epUtc <= 0)
  {
    snprintf(outBuf, bufLen, "--:--");
    return;
  }
  struct tm localTm = {};
  getActiveF1Tm(epUtc, localTm);
  const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  const char *mons[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  if (includeDate)
  {
    snprintf(outBuf, bufLen, "%02d %s %02d:%02d",
             localTm.tm_mday,
             mons[constrain(localTm.tm_mon, 0, 11)],
             localTm.tm_hour, localTm.tm_min);
  }
  else if (includeDay)
  {
    snprintf(outBuf, bufLen, "%s %02d:%02d",
             days[constrain(localTm.tm_wday, 0, 6)],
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

static void parseNextWeekendJson(const String &json)
{
  int racesIdx = json.indexOf("\"Races\":[");
  if (racesIdx < 0)
    return;

  String seasonStr, roundStr, raceName, circuitName, locality, country;
  extractF1String(json, "season", racesIdx, seasonStr);
  extractF1String(json, "round", racesIdx, roundStr);
  extractF1String(json, "raceName", racesIdx, raceName);
  extractF1String(json, "circuitName", racesIdx, circuitName);
  extractF1String(json, "locality", racesIdx, locality);
  extractF1String(json, "country", racesIdx, country);

  raceName.replace(" Grand Prix", " GP");
  circuitName.replace(" Grand Prix", "");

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
  gF1CircuitName = circuitName;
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

static int parseSeasonCalendarJson(const String &json, int seasonYear, F1RaceCalendarItem *outArr, int startIdx, int maxItems, bool includePast)
{
  int pos = json.indexOf("\"Races\"");
  if (pos < 0 || !outArr || startIdx >= maxItems)
    return 0;

  time_t nowUtc = time(nullptr);
  int added = 0;

  auto parseSubSess = [&](const String &blk, const char *key, const char *sName, const char *fName, F1SessionInfo &outS) -> bool {
    String pat = String("\"") + key + "\"";
    int kIdx = blk.indexOf(pat);
    if (kIdx < 0)
      return false;
    int braceStart = blk.indexOf('{', kIdx + pat.length());
    int braceEnd = blk.indexOf('}', braceStart);
    if (braceStart < 0 || braceEnd < 0)
      return false;
    String sub = blk.substring(braceStart, braceEnd + 1);
    String dStr, tStr;
    extractF1String(sub, "date", 0, dStr);
    extractF1String(sub, "time", 0, tStr);
    time_t ep = parseIsoDateTimeUtc(dStr, tStr);
    if (ep <= 0)
      return false;
    strlcpy(outS.shortName, sName, sizeof(outS.shortName));
    strlcpy(outS.fullName, fName, sizeof(outS.fullName));
    outS.epochUtc = ep;
    outS.valid = true;
    return true;
  };

  while ((startIdx + added) < maxItems)
  {
    int rIdx = json.indexOf("\"round\"", pos);
    if (rIdx < 0)
      break;

    int nextR = json.indexOf("\"round\"", rIdx + 8);
    String block = (nextR > rIdx) ? json.substring(rIdx, nextR) : json.substring(rIdx);
    pos = (nextR > rIdx) ? nextR : json.length();

    String roundStr, raceNameStr, circuitStr, locStr, countryStr, dateStr, timeStr;
    extractF1String(block, "round", 0, roundStr);
    extractF1String(block, "raceName", 0, raceNameStr);
    extractF1String(block, "circuitName", 0, circuitStr);
    extractF1String(block, "locality", 0, locStr);
    extractF1String(block, "country", 0, countryStr);

    int fp1Idx = block.indexOf("\"FirstPractice\"");
    String head = (fp1Idx > 0) ? block.substring(0, fp1Idx) : block;
    extractF1String(head, "date", 0, dateStr);
    extractF1String(head, "time", 0, timeStr);

    time_t raceEp = parseIsoDateTimeUtc(dateStr, timeStr);
    bool isUpcoming = (nowUtc < 1700000000L || (raceEp + 14400L) >= nowUtc);
    if (raceEp > 0 && (includePast || isUpcoming))
    {
      int idx = startIdx + added;
      outArr[idx] = F1RaceCalendarItem{};
      outArr[idx].season = seasonYear;
      outArr[idx].round = roundStr.toInt();
      strlcpy(outArr[idx].raceName, raceNameStr.c_str(), sizeof(outArr[idx].raceName));
      strlcpy(outArr[idx].country, countryStr.c_str(), sizeof(outArr[idx].country));
      strlcpy(outArr[idx].locality, locStr.c_str(), sizeof(outArr[idx].locality));
      strlcpy(outArr[idx].circuit, circuitStr.c_str(), sizeof(outArr[idx].circuit));
      formatDateShort(dateStr, outArr[idx].dateShort, sizeof(outArr[idx].dateShort));
      outArr[idx].raceEpochUtc = raceEp;
      outArr[idx].hasSprint = (block.indexOf("\"Sprint\"") >= 0);

      int sCnt = 0;
      if (parseSubSess(block, "FirstPractice", "FP1", "Practice 1", outArr[idx].sessions[sCnt])) sCnt++;
      if (outArr[idx].hasSprint)
      {
        if (parseSubSess(block, "SprintQualifying", "SQ", "Sprint Quali", outArr[idx].sessions[sCnt])) sCnt++;
        if (parseSubSess(block, "Sprint", "SPRINT", "Sprint", outArr[idx].sessions[sCnt])) sCnt++;
      }
      else
      {
        if (parseSubSess(block, "SecondPractice", "FP2", "Practice 2", outArr[idx].sessions[sCnt])) sCnt++;
        if (parseSubSess(block, "ThirdPractice", "FP3", "Practice 3", outArr[idx].sessions[sCnt])) sCnt++;
      }
      if (parseSubSess(block, "Qualifying", "QUALI", "Qualifying", outArr[idx].sessions[sCnt])) sCnt++;

      if (sCnt < 5)
      {
        strlcpy(outArr[idx].sessions[sCnt].shortName, "RACE", sizeof(outArr[idx].sessions[sCnt].shortName));
        strlcpy(outArr[idx].sessions[sCnt].fullName, "Grand Prix", sizeof(outArr[idx].sessions[sCnt].fullName));
        outArr[idx].sessions[sCnt].epochUtc = raceEp;
        outArr[idx].sessions[sCnt].valid = true;
        sCnt++;
      }
      outArr[idx].sessionCount = sCnt;
      outArr[idx].valid = true;
      added++;
    }
  }

  return added;
}

static bool parseSingleRaceResultsBlock(const String &blk, int seasonYear, int roundNum)
{
  int pos = blk.indexOf("\"Results\":[");
  if (pos < 0)
    return false;

  F1RaceResultItem *tmp = new F1RaceResultItem[MAX_F1_RESULTS]();
  if (!tmp)
    return false;

  int count = 0;
  while (count < MAX_F1_RESULTS)
  {
    int numIdx = blk.indexOf("\"number\":\"", pos);
    if (numIdx < 0)
      break;

    int nextNumIdx = blk.indexOf("\"number\":\"", numIdx + 10);
    String driverBlk = (nextNumIdx > numIdx) ? blk.substring(numIdx, nextNumIdx) : blk.substring(numIdx);
    pos = (nextNumIdx > numIdx) ? nextNumIdx : blk.length();

    String posStr, posTxt, ptsStr, codeStr, famStr, teamIdStr, statusStr, timeStr;
    extractF1String(driverBlk, "position", 0, posStr);
    extractF1String(driverBlk, "positionText", 0, posTxt);
    extractF1String(driverBlk, "points", 0, ptsStr);
    extractF1String(driverBlk, "code", 0, codeStr);
    extractF1String(driverBlk, "familyName", 0, famStr);
    extractF1String(driverBlk, "constructorId", 0, teamIdStr);
    extractF1String(driverBlk, "status", 0, statusStr);

    int timeObjIdx = driverBlk.indexOf("\"Time\":{");
    if (timeObjIdx >= 0)
    {
      extractF1String(driverBlk, "time", timeObjIdx, timeStr);
    }

    tmp[count].pos = posStr.toInt();
    strlcpy(tmp[count].posText, posTxt.length() > 0 ? posTxt.c_str() : posStr.c_str(), sizeof(tmp[count].posText));
    strlcpy(tmp[count].code, codeStr.c_str(), sizeof(tmp[count].code));
    strlcpy(tmp[count].name, famStr.c_str(), sizeof(tmp[count].name));
    strlcpy(tmp[count].teamId, teamIdStr.c_str(), sizeof(tmp[count].teamId));
    tmp[count].points = ptsStr.toInt();

    if (timeStr.length() > 0)
    {
      strlcpy(tmp[count].gapOrStatus, timeStr.c_str(), sizeof(tmp[count].gapOrStatus));
    }
    else if (statusStr.startsWith("+"))
    {
      strlcpy(tmp[count].gapOrStatus, statusStr.c_str(), sizeof(tmp[count].gapOrStatus));
    }
    else if (statusStr.length() > 0)
    {
      strlcpy(tmp[count].gapOrStatus, "DNF", sizeof(tmp[count].gapOrStatus));
    }
    else
    {
      strlcpy(tmp[count].gapOrStatus, "-", sizeof(tmp[count].gapOrStatus));
    }

    tmp[count].valid = true;
    count++;
  }

  if (count > 0)
  {
    taskENTER_CRITICAL(&gF1Mux);
    storeCachedRoundResults(seasonYear, roundNum, tmp, count);
    taskEXIT_CRITICAL(&gF1Mux);
    delete[] tmp;
    return true;
  }

  delete[] tmp;
  return false;
}

static bool parseRaceResultsJson(const String &json, int seasonYear, int roundNum)
{
  return parseSingleRaceResultsBlock(json, seasonYear, roundNum);
}

static int gNoResultsSeason = 0;
static int gNoResultsRound = 0;

static void requestF1RaceResults(int seasonYear, int roundNum)
{
  if (seasonYear <= 0 || roundNum <= 0)
    return;

  if (gNoResultsSeason == seasonYear && gNoResultsRound == roundNum)
    return;

  bool alreadyCached = false;
  taskENTER_CRITICAL(&gF1Mux);
  alreadyCached = (findCachedRoundResultsIdx(seasonYear, roundNum) >= 0);
  taskEXIT_CRITICAL(&gF1Mux);
  if (alreadyCached)
    return;

  gReqResultsSeason = seasonYear;
  gReqResultsRound = roundNum;

  if (!f1FetchInProgress && WiFi.status() == WL_CONNECTED)
  {
    startBackgroundF1Fetch(false);
  }
}

static bool readHttpStreamToString(HTTPClient &http, String &outBody, size_t reserveBytes)
{
  outBody = "";
  outBody.reserve(reserveBytes);
  WiFiClient *stream = http.getStreamPtr();
  if (!stream)
    return false;

  char buf[513];
  unsigned long lastDataMs = millis();
  while (http.connected() || stream->available() > 0)
  {
    int avail = stream->available();
    if (avail > 0)
    {
      int toRead = min(avail, 512);
      int n = stream->readBytes(buf, toRead);
      if (n > 0)
      {
        buf[n] = '\0';
        outBody += buf;
        lastDataMs = millis();
      }
    }
    else
    {
      if (millis() - lastDataMs > 2500UL)
        break;
      delay(5);
    }
  }
  return outBody.length() > 0;
}

static bool fetchJolpicaUrl(WiFiClientSecure &secClient, const char *path, String &outBody)
{
  HTTPClient http;
  http.useHTTP10(true);
  http.setReuse(false);
  http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  String url = String("https://") + "api.jolpi.ca" + "/ergast/f1/" + String(path);
  Serial.printf("[F1] GET %s (freeHeap=%u, maxAlloc=%u)\n", url.c_str(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  if (!http.begin(secClient, url))
  {
    Serial.println("[F1] TLS begin failed");
    return false;
  }

  http.addHeader("User-Agent", "CountdownDisplayESP32/1.0");
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK)
  {
    readHttpStreamToString(http, outBody, 24000);
    ok = (outBody.indexOf("\"MRData\"") >= 0);
    Serial.printf("[F1] HTTP 200 len=%d ok=%d\n", outBody.length(), ok ? 1 : 0);
    }
  else
  {
    Serial.printf("[F1] HTTP ERR %d for %s\n", code, path);
  }
  http.end();
  secClient.stop();
  return ok;
}
static bool fetchSportstimesYearJson(WiFiClientSecure &secClient, int year, String &outBody)
{
  HTTPClient http;
  http.setReuse(false);
  http.setTimeout(8000);
  http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

  String host = String("raw.") + "githubusercontent.com";
  String url = "https://" + host + "/sportstimes/f1/main/_db/f1/" + String(year) + ".json";
  Serial.printf("[F1] Fallback GET %s (freeHeap=%u, maxAlloc=%u)\n", url.c_str(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  if (!http.begin(secClient, url))
    return false;

  http.addHeader("User-Agent", "CountdownDisplayESP32/1.0");
  int code = http.GET();
  bool ok = false;
  if (code == HTTP_CODE_OK)
  {
    outBody = http.getString();
    ok = (outBody.indexOf("\"races\"") >= 0 && outBody.indexOf("\"sessions\"") >= 0);
    Serial.printf("[F1] Sportstimes HTTP 200 len=%d ok=%d\n", outBody.length(), ok ? 1 : 0);
  }
  else
  {
    Serial.printf("[F1] Sportstimes HTTP ERR %d\n", code);
  }
  http.end();
  secClient.stop();
  return ok;
}

static int parseSportstimesFallback(const String &json, int seasonYear, F1RaceCalendarItem *outCal, int startIdx, int maxItems, bool wantWeekend, bool includePast)
{
  int racesKey = json.indexOf("\"races\"");
  int racesIdx = (racesKey >= 0) ? json.indexOf('[', racesKey) : -1;
  if (racesIdx < 0)
    return 0;

  time_t nowUtc = time(nullptr);
  int added = 0;
  bool foundWeekend = false;

  int pos = racesIdx;
  while ((outCal == nullptr || (startIdx + added) < maxItems))
  {
    int nameIdx = json.indexOf("\"name\"", pos);
    if (nameIdx < 0)
      break;

    int nextNameIdx = json.indexOf("\"name\"", nameIdx + 6);
    String block = (nextNameIdx > nameIdx) ? json.substring(nameIdx, nextNameIdx) : json.substring(nameIdx);
    pos = (nextNameIdx > nameIdx) ? nextNameIdx : json.length();

    String rName, locStr;
    extractF1String(block, "name", 0, rName);
    extractF1String(block, "location", 0, locStr);

    int roundNum = added + 1;
    int rKey = block.indexOf("\"round\"");
    if (rKey >= 0)
    {
      int numStart = block.indexOf(':', rKey + 7);
      if (numStart >= 0)
      {
        numStart++;
        while (numStart < (int)block.length() && !isdigit(block[numStart]))
          numStart++;
        int parsedR = block.substring(numStart).toInt();
        if (parsedR > 0)
          roundNum = parsedR;
      }
    }

    int sessKey = block.indexOf("\"sessions\"");
    int sessStart = (sessKey >= 0) ? block.indexOf('{', sessKey) : -1;
    int sessEnd = (sessStart >= 0) ? block.indexOf('}', sessStart) : -1;
    if (sessStart < 0 || sessEnd < 0)
      continue;

    String sessSub = block.substring(sessStart, sessEnd + 1);

    auto parseIsoZ = [&](const char *key) -> time_t {
      String iso;
      if (!extractF1String(sessSub, key, 0, iso) || iso.length() < 19)
        return 0;
      return parseIsoDateTimeUtc(iso.substring(0, 10), iso.substring(11, 19));
    };

    time_t gpEp = parseIsoZ("gp");
    if (gpEp <= 0)
      continue;

    bool isUpcoming = (nowUtc < 1700000000L || (gpEp + 14400L) >= nowUtc);
    if (!includePast && !isUpcoming)
      continue;

    F1SessionInfo tmpSess[6] = {};
    int sCount = 0;
    auto addSess = [&](const char *key, const char *sLbl, const char *fLbl) {
      time_t ep = parseIsoZ(key);
      if (ep > 0 && sCount < 6)
      {
        strlcpy(tmpSess[sCount].shortName, sLbl, sizeof(tmpSess[sCount].shortName));
        strlcpy(tmpSess[sCount].fullName, fLbl, sizeof(tmpSess[sCount].fullName));
        tmpSess[sCount].epochUtc = ep;
        tmpSess[sCount].valid = true;
        sCount++;
      }
    };

    addSess("fp1", "FP1", "Practice 1");
    addSess("fp2", "FP2", "Practice 2");
    addSess("fp3", "FP3", "Practice 3");
    addSess("sprintQualifying", "SQ", "Sprint Quali");
    addSess("sprint", "SPRINT", "Sprint Race");
    addSess("qualifying", "QUALI", "Qualifying");
    addSess("gp", "RACE", "Grand Prix");

    for (int i = 0; i < sCount - 1; i++)
    {
      for (int j = i + 1; j < sCount; j++)
      {
        if (tmpSess[j].epochUtc < tmpSess[i].epochUtc)
        {
          F1SessionInfo sw = tmpSess[i];
          tmpSess[i] = tmpSess[j];
          tmpSess[j] = sw;
        }
      }
    }
    if (sCount > 5)
      sCount = 5;

    if (outCal != nullptr && (startIdx + added) < maxItems)
    {
      int idx = startIdx + added;
      String gpIso;
      extractF1String(sessSub, "gp", 0, gpIso);
      outCal[idx] = F1RaceCalendarItem{};
      outCal[idx].season = seasonYear;
      outCal[idx].round = roundNum;
      strlcpy(outCal[idx].raceName, rName.c_str(), sizeof(outCal[idx].raceName));
      strlcpy(outCal[idx].locality, locStr.c_str(), sizeof(outCal[idx].locality));
      formatDateShort(gpIso.substring(0, 10), outCal[idx].dateShort, sizeof(outCal[idx].dateShort));
      outCal[idx].raceEpochUtc = gpEp;
      outCal[idx].hasSprint = (sessSub.indexOf("\"sprint\"") >= 0);
      for (int i = 0; i < sCount; i++)
        outCal[idx].sessions[i] = tmpSess[i];
      outCal[idx].sessionCount = sCount;
      outCal[idx].valid = true;
      added++;
    }

    if (wantWeekend && isUpcoming && !foundWeekend && sCount > 0)
    {
      String gpTitle = rName;
      if (!gpTitle.endsWith("GP") && !gpTitle.endsWith("Grand Prix"))
        gpTitle += " GP";

      taskENTER_CRITICAL(&gF1Mux);
      gF1Season = seasonYear;
      gF1Round = roundNum;
      gF1RaceName = gpTitle;
      gF1CircuitName = locStr;
      gF1Locality = locStr;
      gF1Country = "";
      gF1SessionCount = sCount;
      for (int i = 0; i < 5; i++)
        gF1Sessions[i] = (i < sCount) ? tmpSess[i] : F1SessionInfo{};
      gHasF1Weekend = true;
      taskEXIT_CRITICAL(&gF1Mux);
      foundWeekend = true;
    }

    if (outCal == nullptr && foundWeekend)
      break;
  }

  return added;
}

static void fillCarbonFiberSlice(TFT_eSprite &spr, int16_t startY, int16_t sliceH);

void drawF1WeekendStrip(int16_t stripY, int16_t stripH, time_t nowUtc)
{
  F1SessionInfo snap[5] = {};
  int count = 0;
  bool isPastRace = false;
  int selSeason = 0;
  int selRound = 0;

  taskENTER_CRITICAL(&gF1Mux);
  if (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount)
  {
    const F1RaceCalendarItem &item = gF1Calendar[gSelectedF1Round];
    selSeason = item.season;
    selRound = item.round;
    isPastRace = (nowUtc > 1700000000L && item.raceEpochUtc > 0 && (item.raceEpochUtc + 14400L) < nowUtc);
    if (item.sessionCount > 0)
    {
      count = item.sessionCount;
      for (int i = 0; i < 5; i++)
        snap[i] = item.sessions[i];
    }
    else if (item.raceEpochUtc > 0)
    {
      snap[0].valid = true;
      strlcpy(snap[0].shortName, "RACE", sizeof(snap[0].shortName));
      strlcpy(snap[0].fullName, "Grand Prix", sizeof(snap[0].fullName));
      snap[0].epochUtc = item.raceEpochUtc;
      count = 1;
    }
  }
  else
  {
    selSeason = gF1Season;
    selRound = gF1Round;
    count = gF1SessionCount;
    for (int i = 0; i < 5; i++)
      snap[i] = gF1Sessions[i];
    if (count > 0 && snap[count - 1].valid && (snap[count - 1].epochUtc + 14400L) < nowUtc)
      isPastRace = true;
  }
  taskEXIT_CRITICAL(&gF1Mux);

  const bool big = (DISP_W >= 600);
  const int16_t marginX = big ? 16 : 6;
  const int16_t gap = big ? 10 : 5;
  const int16_t cardW = (DISP_W - (marginX * 2) - (gap * 4)) / 5;
  const int16_t halfH = stripH / 2;

  if (countdownFgSprite.width() != DISP_W || countdownFgSprite.height() < halfH)
  {
    topTimeSprite.deleteSprite();
    countdownFgSprite.setColorDepth(16);
    if (countdownFgSprite.createSprite(DISP_W, big ? 80 : 48) == nullptr)
      return;
  }

  F1RaceResultItem top5[5] = {};
  int resCount = 0;
  if (isPastRace && selRound > 0)
  {
    taskENTER_CRITICAL(&gF1Mux);
    int cIdx = findCachedRoundResultsIdx(selSeason, selRound);
    if (cIdx >= 0)
    {
      resCount = min(5, gF1ResultsCache[cIdx].count);
      for (int i = 0; i < resCount; i++)
        top5[i] = gF1ResultsCache[cIdx].items[i];
    }
    taskEXIT_CRITICAL(&gF1Mux);

    if (resCount == 0)
      requestF1RaceResults(selSeason, selRound);
  }

  F1SessionInfo slots[5] = {};
  int nextSlot = -1;
  if (!isPastRace)
  {
    if (count == 1 && snap[0].valid)
    {
      slots[4] = snap[0];
    }
    else
    {
      for (int i = 0; i < count && i < 5; i++)
        slots[i] = snap[i];
    }
    for (int i = 0; i < 5; i++)
    {
      if (slots[i].valid && slots[i].epochUtc > nowUtc)
      {
        nextSlot = i;
        break;
      }
    }
  }

  const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

  for (int half = 0; half < 2; half++)
  {
    int16_t yOff = half * halfH;
    fillCarbonFiberSlice(countdownFgSprite, stripY + yOff, halfH);

    auto drawCardGlassHalf = [&](int16_t x, int16_t w, bool isNext, bool isDone) {
      uint16_t tintCol   = isNext ? 0x0A42 : TFT_BLACK;
      uint8_t  tintAlpha = isNext ? 145 : 135;
      uint16_t borderCol = isNext ? F1_SUCCESS : (isDone ? 0x528A : 0x7BEF);

      int16_t pyStart = (half == 0) ? 1 : 0;
      int16_t pyEnd   = (half == 0) ? halfH : (halfH - 1);
      for (int16_t py = pyStart; py < pyEnd; py++)
      {
        for (int16_t px = x + 1; px < x + w - 1; px++)
        {
          countdownFgSprite.drawPixel(px, py, tft.alphaBlend(tintAlpha, tintCol, countdownFgSprite.readPixel(px, py)));
        }
      }
      countdownFgSprite.drawRoundRect(x, -yOff, w, stripH, 7, borderCol);
    };

    countdownFgSprite.setFreeFont(nullptr);
    countdownFgSprite.setTextFont(big ? 4 : 2);
    countdownFgSprite.setTextSize(1);
    countdownFgSprite.setTextDatum(MC_DATUM);

    if (isPastRace)
    {
      if (selRound == 0)
      {
        drawCardGlassHalf(big ? 100 : 40, DISP_W - (big ? 200 : 80), false, true);
        countdownFgSprite.setTextColor(F1_TEXT_MUTED);
        countdownFgSprite.drawString("Pre-Season Testing Complete", DISP_W / 2, (stripH / 2) - yOff, big ? 4 : 2);
      }
      else if (resCount == 0)
      {
        drawCardGlassHalf(big ? 100 : 40, DISP_W - (big ? 200 : 80), false, false);
        countdownFgSprite.setTextColor(TFT_GOLD);
        countdownFgSprite.drawString(f1FetchInProgress ? "Loading Race Results..." : "Tap for Race Results", DISP_W / 2, (stripH / 2) - yOff, big ? 4 : 2);
      }
      else
      {
        const uint8_t stripFnt = big ? 4 : 2;
        const int16_t row1Y = big ? 28 : 15;
        const int16_t row2Y = big ? 66 : 33;
        const int16_t row3Y = big ? 104 : 50;

        for (int i = 0; i < resCount; i++)
        {
          int16_t cx = marginX + i * (cardW + gap);
          int16_t midX = cx + (cardW / 2);
          bool isWinner = (i == 0);
          uint16_t teamCol = teamIdToColor(top5[i].teamId);

          drawCardGlassHalf(cx, cardW, isWinner, false);
          if (half == 0)
            countdownFgSprite.fillRoundRect(cx + (big ? 14 : 8), big ? 5 : 3, cardW - (big ? 28 : 16), big ? 5 : 3, 2, teamCol);

          countdownFgSprite.setTextColor(isWinner ? TFT_GOLD : F1_TEXT_MUTED);
          countdownFgSprite.drawString("P" + String(top5[i].pos), midX, row1Y - yOff, stripFnt);

          const char *drvLbl = (strlen(top5[i].code) > 0) ? top5[i].code : top5[i].name;
          countdownFgSprite.setTextColor(TFT_WHITE);
          countdownFgSprite.drawString(drvLbl, midX, row2Y - yOff, stripFnt);

          countdownFgSprite.setTextColor(isWinner ? F1_SUCCESS : TFT_SILVER);
          countdownFgSprite.drawString("+" + String(top5[i].points) + "p", midX, row3Y - yOff, stripFnt);
        }
      }
    }
    else
    {
      const uint8_t stripFnt = big ? 4 : 2;
      const int16_t hdrY  = big ? 26 : 13;
      const int16_t midY1 = big ? 66 : 32;
      const int16_t midY2 = big ? 104 : 49;
      const int16_t doneY = big ? 82 : 40;

      for (int i = 0; i < 5; i++)
      {
        if (!slots[i].valid)
          continue;

        int16_t cx = marginX + i * (cardW + gap);
        int16_t midX = cx + (cardW / 2);
        bool isNext = (i == nextSlot);
        bool isDone = (slots[i].epochUtc <= nowUtc && !isNext);
        uint16_t titleCol = isNext ? TFT_WHITE : (isDone ? F1_TEXT_MUTED : TFT_SILVER);

        drawCardGlassHalf(cx, cardW, isNext, isDone);

        if (isNext && i > 0 && slots[i - 1].valid)
        {
          int16_t ax = cx - (big ? 5 : 3);
          int16_t ay = (stripH / 2) - yOff;
          if (ay >= 1 && ay < halfH - 1)
          {
            countdownFgSprite.drawLine(ax - 3, ay, ax + 1, ay, F1_SUCCESS);
            countdownFgSprite.drawPixel(ax, ay - 1, F1_SUCCESS);
            countdownFgSprite.drawPixel(ax, ay + 1, F1_SUCCESS);
          }
        }

        bool isRace = (strcmp(slots[i].shortName, "RACE") == 0);
        if (isRace)
        {
          if (half == 0)
          {
            int16_t sq = big ? 3 : 2;
            int16_t fx = cx + (big ? 16 : 6);
            int16_t fy = big ? 20 : 9;
            for (int r = 0; r < 3; r++)
              for (int c = 0; c < 4; c++)
                if ((r + c) % 2 == 0)
                  countdownFgSprite.fillRect(fx + c * sq, fy + r * sq, sq, sq, isDone ? TFT_SILVER : TFT_WHITE);
          }
          countdownFgSprite.setTextColor(titleCol);
          countdownFgSprite.drawString("RACE", midX + (big ? 10 : 5), hdrY - yOff, stripFnt);
        }
        else
        {
          countdownFgSprite.setTextColor(titleCol);
          countdownFgSprite.drawString(slots[i].shortName, midX, hdrY - yOff, stripFnt);
        }

        if (isDone)
        {
          countdownFgSprite.setTextColor(F1_TEXT_MUTED);
          countdownFgSprite.drawString("Done", midX, doneY - yOff, stripFnt);
        }
        else
        {
          struct tm locTm = {};
          getActiveF1Tm(slots[i].epochUtc, locTm);
          char dayDateBuf[12];
          char timeBuf[8];
          snprintf(dayDateBuf, sizeof(dayDateBuf), "%s %02d",
                   days[constrain(locTm.tm_wday, 0, 6)], locTm.tm_mday);
          snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", locTm.tm_hour, locTm.tm_min);

          countdownFgSprite.setTextColor(isNext ? TFT_GOLD : TFT_SILVER);
          countdownFgSprite.drawString(dayDateBuf, midX, midY1 - yOff, stripFnt);
          countdownFgSprite.setTextColor(isNext ? F1_SUCCESS : F1_TEXT_MUTED);
          countdownFgSprite.drawString(timeBuf, midX, midY2 - yOff, stripFnt);
        }
      }
    }

    countdownFgSprite.pushSprite(0, stripY + yOff, 0, 0, DISP_W, halfH);
  }

  tft.setTextDatum(TL_DATUM);
}

static char gF1SplashStatus[40] = "Syncing race schedule...";
static uint8_t gF1SplashPct = 5;

static void setF1SplashStep(const char *msg, uint8_t pct)
{
  taskENTER_CRITICAL(&gF1Mux);
  strlcpy(gF1SplashStatus, msg, sizeof(gF1SplashStatus));
  gF1SplashPct = pct;
  taskEXIT_CRITICAL(&gF1Mux);
}

static int fetchAndCacheSeasonResultsStreaming(WiFiClientSecure &secClient, int seasonYear)
{
  int roundsCached = 0;

  for (int offset = 0; offset <= 500; offset += 100)
  {
    if (!gF1ModeEnabled || WiFi.status() != WL_CONNECTED)
      break;

    char stepBuf[40];
    snprintf(stepBuf, sizeof(stepBuf), "Caching %d results (%d/6)...", seasonYear, (offset / 100) + 1);
    setF1SplashStep(stepBuf, (uint8_t)(75 + ((offset / 100) * 4)));

    HTTPClient http;
    http.useHTTP10(true);
    http.setReuse(false);
    http.setTimeout(10000);
    http.setFollowRedirects(HTTPC_STRICT_FOLLOW_REDIRECTS);

    String url = String("https://") + "api.jolpi.ca" + "/ergast/f1/" +
                 String(seasonYear) + "/results.json?limit=100&offset=" + String(offset);
    Serial.printf("[F1] Batch GET offset=%d (freeHeap=%u, maxAlloc=%u)\n",
                  offset, ESP.getFreeHeap(), ESP.getMaxAllocHeap());

    if (!http.begin(secClient, url))
      break;

    http.addHeader("User-Agent", "CountdownDisplayESP32/1.0");
    int code = http.GET();
    if (code != HTTP_CODE_OK)
    {
      http.end();
      secClient.stop();
      break;
    }

    WiFiClient *stream = http.getStreamPtr();
    if (!stream)
    {
      http.end();
      secClient.stop();
      break;
    }

    String raceBuf;
    raceBuf.reserve(10240);
    char chunk[513];
    int pageRaces = 0;
    unsigned long lastDataMs = millis();

    auto flushRaceBuf = [&](String &buf) {
      int rKey = buf.indexOf("\"round\":\"");
      if (rKey < 0)
        return;
      String rndStr;
      if (extractF1String(buf, "round", rKey, rndStr))
      {
        int rnd = rndStr.toInt();
        if (rnd > 0 && parseSingleRaceResultsBlock(buf, seasonYear, rnd))
        {
          roundsCached++;
          pageRaces++;
        }
      }
    };

    while (http.connected() || stream->available() > 0)
    {
      int avail = stream->available();
      if (avail > 0)
      {
        int n = stream->readBytes(chunk, min(avail, 512));
        if (n > 0)
        {
          chunk[n] = '\0';
          raceBuf += chunk;
          lastDataMs = millis();

          int firstSeason = raceBuf.indexOf("\"season\":\"");
          if (firstSeason >= 0)
          {
            int secondSeason = raceBuf.indexOf("\"season\":\"", firstSeason + 12);
            while (secondSeason > firstSeason)
            {
              String oneRace = raceBuf.substring(firstSeason, secondSeason);
              flushRaceBuf(oneRace);
              raceBuf.remove(0, secondSeason);
              firstSeason = raceBuf.indexOf("\"season\":\"");
              secondSeason = (firstSeason >= 0) ? raceBuf.indexOf("\"season\":\"", firstSeason + 12) : -1;
            }
          }
        }
      }
      else
      {
        if (millis() - lastDataMs > 4000UL)
          break;
        delay(5);
      }
    }

    if (raceBuf.indexOf("\"Results\":[") >= 0)
    {
      flushRaceBuf(raceBuf);
    }

    http.end();
    secClient.stop();

    if (pageRaces == 0)
      break;
    delay(60);
  }

  Serial.printf("[F1] Batch cached %d rounds for %d\n", roundsCached, seasonYear);
  return roundsCached;
}

static void f1FetchTask(void *pvParameters)
{
  (void)pvParameters;
  extern volatile bool weatherFetchInProgress;

  unsigned long taskStartMs = millis();
  unsigned long waitWxStart = millis();
  setF1SplashStep("Waiting for network...", 5);
  while (weatherFetchInProgress && (millis() - waitWxStart < 8000UL))
  {
    delay(100);
  }

  Serial.printf("[F1] Task started, fullHub=%d (freeHeap=%u, maxAlloc=%u)\n",
                gFetchFullF1Hub ? 1 : 0, ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  if (WiFi.status() == WL_CONNECTED)
  {
    WiFiClientSecure secClient;
    secClient.setInsecure();
    secClient.setTimeout(8000);

    String body;

    struct tm nowTm = {};
    time_t nowEp = time(nullptr);
    gmtime_r(&nowEp, &nowTm);
    int curYear = (nowTm.tm_year >= 124) ? (nowTm.tm_year + 1900) : 2026;

    // 1. Fetch curYear (2026) and nextYear (2027) calendars directly into gF1Calendar
    if (gFetchFullF1Hub)
    {
      setF1SplashStep("Fetching 2026 schedule...", 15);
      taskENTER_CRITICAL(&gF1Mux);
      gF1CalendarCount = 0;
      for (int i = 0; i < MAX_F1_CALENDAR; i++)
        gF1Calendar[i] = F1RaceCalendarItem{};
      taskEXIT_CRITICAL(&gF1Mux);

      int totalCal = 0;
      for (int attempt = 0; attempt < 2 && totalCal == 0; attempt++)
      {
        if (attempt > 0)
          delay(250);
        if (fetchSportstimesYearJson(secClient, curYear, body))
        {
          taskENTER_CRITICAL(&gF1Mux);
          totalCal += parseSportstimesFallback(body, curYear, gF1Calendar, totalCal, MAX_F1_CALENDAR, false, true);
          taskEXIT_CRITICAL(&gF1Mux);
        }
        body = String();
      }
      if (totalCal == 0)
      {
        String curYrCal = String(curYear) + ".json?limit=100";
        if (fetchJolpicaUrl(secClient, curYrCal.c_str(), body))
        {
          taskENTER_CRITICAL(&gF1Mux);
          totalCal += parseSeasonCalendarJson(body, curYear, gF1Calendar, totalCal, MAX_F1_CALENDAR, true);
          taskEXIT_CRITICAL(&gF1Mux);
        }
        body = String();
      }
      Serial.printf("[F1] Loaded %d rounds for %d\n", totalCal, curYear);

      bool hasFutureInCur = false;
      taskENTER_CRITICAL(&gF1Mux);
      for (int i = 0; i < totalCal; i++)
      {
        if ((gF1Calendar[i].raceEpochUtc + 14400L) >= nowEp)
        {
          hasFutureInCur = true;
          break;
        }
      }
      taskEXIT_CRITICAL(&gF1Mux);

      if (!hasFutureInCur && totalCal < MAX_F1_CALENDAR)
      {
        setF1SplashStep("Fetching 2027 schedule...", 35);
        if (totalCal == 0)
        {
          taskENTER_CRITICAL(&gF1Mux);
          F1RaceCalendarItem &prevItem = gF1Calendar[0];
          prevItem = F1RaceCalendarItem{};
          prevItem.season = curYear;
          prevItem.round = 23;
          strlcpy(prevItem.raceName, "Abu Dhabi Grand Prix", sizeof(prevItem.raceName));
          strlcpy(prevItem.country, "UAE", sizeof(prevItem.country));
          strlcpy(prevItem.locality, "Yas Marina", sizeof(prevItem.locality));
          strlcpy(prevItem.dateShort, "06 Dec", sizeof(prevItem.dateShort));
          prevItem.raceEpochUtc = 1796562000L;
          prevItem.sessions[0].valid = true;
          strlcpy(prevItem.sessions[0].shortName, "RACE", sizeof(prevItem.sessions[0].shortName));
          strlcpy(prevItem.sessions[0].fullName, "Grand Prix", sizeof(prevItem.sessions[0].fullName));
          prevItem.sessions[0].epochUtc = prevItem.raceEpochUtc;
          prevItem.sessionCount = 1;
          prevItem.valid = true;
          taskEXIT_CRITICAL(&gF1Mux);
          totalCal = 1;
        }

        if ((curYear + 1) == 2027 && totalCal < MAX_F1_CALENDAR)
        {
          const time_t testDay1Utc = 1803452400L; // 2027-02-24 07:00:00 UTC
          const time_t testDay4EndUtc = testDay1Utc + (3L * 86400L) + 32400L;

          taskENTER_CRITICAL(&gF1Mux);
          F1RaceCalendarItem &tItem = gF1Calendar[totalCal];
          tItem = F1RaceCalendarItem{};
          tItem.season = 2027;
          tItem.round = 0;
          strlcpy(tItem.raceName, "Pre-Season Testing", sizeof(tItem.raceName));
          strlcpy(tItem.country, "Bahrain", sizeof(tItem.country));
          strlcpy(tItem.locality, "Sakhir", sizeof(tItem.locality));
          strlcpy(tItem.circuit, "Bahrain International Circuit", sizeof(tItem.circuit));
          strlcpy(tItem.dateShort, "24-27 Feb", sizeof(tItem.dateShort));
          tItem.raceEpochUtc = testDay4EndUtc;
          tItem.hasSprint = false;
          tItem.sessionCount = 4;
          tItem.valid = true;

          const char *dayShort[4] = {"DAY 1", "DAY 2", "DAY 3", "DAY 4"};
          const char *dayFull[4]  = {"Testing Day 1", "Testing Day 2", "Testing Day 3", "Testing Day 4"};
          for (int d = 0; d < 4; d++)
          {
            strlcpy(tItem.sessions[d].shortName, dayShort[d], sizeof(tItem.sessions[d].shortName));
            strlcpy(tItem.sessions[d].fullName, dayFull[d], sizeof(tItem.sessions[d].fullName));
            tItem.sessions[d].epochUtc = testDay1Utc + ((time_t)d * 86400L);
            tItem.sessions[d].valid = true;
          }

          if (nowEp < testDay4EndUtc)
          {
            gF1Season = 2027;
            gF1Round = 0;
            gF1RaceName = "Pre-Season Testing";
            gF1CircuitName = "Bahrain International Circuit";
            gF1Locality = "Sakhir";
            gF1Country = "Bahrain";
            gF1SessionCount = 4;
            for (int d = 0; d < 4; d++)
              gF1Sessions[d] = tItem.sessions[d];
            gF1Sessions[4] = F1SessionInfo{};
            gHasF1Weekend = true;
          }
          taskEXIT_CRITICAL(&gF1Mux);
          totalCal++;
        }

        int addedNext = 0;
        for (int attempt = 0; attempt < 2 && addedNext == 0; attempt++)
        {
          if (attempt > 0)
            delay(250);
          if (fetchSportstimesYearJson(secClient, curYear + 1, body))
          {
            taskENTER_CRITICAL(&gF1Mux);
            addedNext = parseSportstimesFallback(body, curYear + 1, gF1Calendar, totalCal, MAX_F1_CALENDAR, !gHasF1Weekend, false);
            taskEXIT_CRITICAL(&gF1Mux);
          }
          body = String();
        }
        if (addedNext == 0)
        {
          String nextYrCal = String(curYear + 1) + ".json?limit=100";
          if (fetchJolpicaUrl(secClient, nextYrCal.c_str(), body))
          {
            taskENTER_CRITICAL(&gF1Mux);
            addedNext = parseSeasonCalendarJson(body, curYear + 1, gF1Calendar, totalCal, MAX_F1_CALENDAR, false);
            taskEXIT_CRITICAL(&gF1Mux);
          }
          body = String();
        }

        if (addedNext == 0 && (curYear + 1) == 2027 && (totalCal + 3) <= MAX_F1_CALENDAR)
        {
          struct SeedRace { int rnd; const char *name; const char *country; const char *loc; const char *dt; time_t ep; };
          const SeedRace seeds[3] = {
            {1, "Australian Grand Prix", "Australia", "Melbourne", "14 Mar", 1804993200L},
            {2, "Chinese Grand Prix",    "China",     "Shanghai",  "21 Mar", 1805612400L},
            {3, "Japanese Grand Prix",   "Japan",     "Suzuka",    "04 Apr", 1806814800L}
          };
          taskENTER_CRITICAL(&gF1Mux);
          for (int s = 0; s < 3; s++)
          {
            F1RaceCalendarItem &it = gF1Calendar[totalCal + s];
            it = F1RaceCalendarItem{};
            it.season = 2027;
            it.round = seeds[s].rnd;
            strlcpy(it.raceName, seeds[s].name, sizeof(it.raceName));
            strlcpy(it.country, seeds[s].country, sizeof(it.country));
            strlcpy(it.locality, seeds[s].loc, sizeof(it.locality));
            strlcpy(it.dateShort, seeds[s].dt, sizeof(it.dateShort));
            it.raceEpochUtc = seeds[s].ep;
            it.sessions[0].valid = true;
            strlcpy(it.sessions[0].shortName, "RACE", sizeof(it.sessions[0].shortName));
            strlcpy(it.sessions[0].fullName, "Grand Prix", sizeof(it.sessions[0].fullName));
            it.sessions[0].epochUtc = seeds[s].ep;
            it.sessionCount = 1;
            it.valid = true;
          }
          taskEXIT_CRITICAL(&gF1Mux);
          addedNext = 3;
        }

        Serial.printf("[F1] Appended %d upcoming rounds for %d\n", addedNext, curYear + 1);
        totalCal += addedNext;
      }

      if (totalCal > 0)
      {
        taskENTER_CRITICAL(&gF1Mux);
        gF1CalendarCount = totalCal;
        gSelectedF1Round = -1;
        taskEXIT_CRITICAL(&gF1Mux);
      }
    }
    // 2. Fallback next-weekend check only if calendar didn't already populate gHasF1Weekend
    bool needWeekend = false;
    taskENTER_CRITICAL(&gF1Mux);
    needWeekend = !gHasF1Weekend;
    taskEXIT_CRITICAL(&gF1Mux);

    if (needWeekend)
    {
      bool gotWeekend = false;
      if (fetchJolpicaUrl(secClient, "current/next.json", body) && body.indexOf("\"raceName\"") >= 0)
      {
        parseNextWeekendJson(body);
        gotWeekend = true;
      }
      body = String();

      if (!gotWeekend)
      {
        if (fetchSportstimesYearJson(secClient, curYear + 1, body))
        {
          parseSportstimesFallback(body, curYear + 1, nullptr, 0, 0, true, false);
          taskENTER_CRITICAL(&gF1Mux);
          gotWeekend = gHasF1Weekend;
          taskEXIT_CRITICAL(&gF1Mux);
        }
        body = String();
      }
      if (!gotWeekend && fetchJolpicaUrl(secClient, "current/last.json", body) && body.indexOf("\"raceName\"") >= 0)
      {
        parseNextWeekendJson(body);
      }
      body = String();
    }

    while ((gFetchFullF1Hub || gReqResultsRound > 0) && WiFi.status() == WL_CONNECTED)
    {
      if (gFetchFullF1Hub)
      {
        gFetchFullF1Hub = false;

        // 3. Drivers & Constructors
        setF1SplashStep("Fetching driver standings...", 55);
        int drvCnt = 0;
        if (fetchJolpicaUrl(secClient, "current/driverStandings.json?limit=10", body))
          parseDriverStandingsJson(body);
        body = String();
        taskENTER_CRITICAL(&gF1Mux);
        drvCnt = gF1DriverCount;
        taskEXIT_CRITICAL(&gF1Mux);
        if (drvCnt == 0)
        {
          String yrDrv = String(curYear) + "/driverStandings.json?limit=10";
          if (fetchJolpicaUrl(secClient, yrDrv.c_str(), body))
            parseDriverStandingsJson(body);
          body = String();
        }

        setF1SplashStep("Fetching team standings...", 70);
        int conCnt = 0;
        if (fetchJolpicaUrl(secClient, "current/constructorStandings.json?limit=10", body))
          parseConstructorStandingsJson(body);
        body = String();
        taskENTER_CRITICAL(&gF1Mux);
        conCnt = gF1ConstructorCount;
        taskEXIT_CRITICAL(&gF1Mux);
        if (conCnt == 0)
        {
          String yrCon = String(curYear) + "/constructorStandings.json?limit=10";
          if (fetchJolpicaUrl(secClient, yrCon.c_str(), body))
            parseConstructorStandingsJson(body);
          body = String();
        }

        // 4. Batch-stream all completed race results for curYear in a single TLS session
        fetchAndCacheSeasonResultsStreaming(secClient, curYear);
      }

      // 5. On-demand priority race results fetch if user selected an uncached round
      int reqS = gReqResultsSeason;
      int reqR = gReqResultsRound;
      if (reqS > 0 && reqR > 0)
      {
        gReqResultsSeason = 0;
        gReqResultsRound = 0;

        bool alreadyCached = false;
        taskENTER_CRITICAL(&gF1Mux);
        alreadyCached = (findCachedRoundResultsIdx(reqS, reqR) >= 0);
        taskEXIT_CRITICAL(&gF1Mux);

        if (!alreadyCached)
        {
          String resPath = String(reqS) + "/" + String(reqR) + "/results.json?limit=30";
          if (fetchJolpicaUrl(secClient, resPath.c_str(), body))
          {
            if (!parseRaceResultsJson(body, reqS, reqR))
            {
              gNoResultsSeason = reqS;
              gNoResultsRound = reqR;
            }
          }
          body = String();
        }
      }
    }
  }

  setF1SplashStep("Schedule ready!", 100);
  unsigned long elapsed = millis() - taskStartMs;
  if (!gF1MainScreenDrawn && elapsed < 1200UL)
  {
    delay(1200UL - elapsed);
  }

  f1ReadyToDraw = true;
  f1FetchInProgress = false;
  vTaskDelete(nullptr);
}

void startBackgroundF1Fetch(bool fullHub)
{
  if (f1FetchInProgress)
    return;

  // Free TFT sprites temporarily so mbedTLS has >50 KB contiguous heap for TLS handshakes
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  f1FetchInProgress = true;
  if (fullHub)
    gFetchFullF1Hub = true;

  BaseType_t ok = xTaskCreatePinnedToCore(
      f1FetchTask,
      "f1Fetch",
      10240,
      nullptr,
      1,
      nullptr,
      0);

  if (ok != pdPASS)
  {
    f1FetchInProgress = false;
    Serial.println("[F1] Failed to spawn background task");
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
      outSession = gF1Sessions[gF1SessionCount - 1];
      found = outSession.valid;
    }
  }
  taskEXIT_CRITICAL(&gF1Mux);

  return found;
}
static uint16_t cfShade565(uint8_t lum)
{
  uint8_t v = constrain((int)lum, 10, 170);
  uint16_t r = (uint16_t)((v * 31) / 255);
  uint16_t g = (uint16_t)((v * 63) / 255);
  uint16_t b = (uint16_t)(((v + 6) * 31) / 255); // crisp graphite-silver highlight
  return (r << 11) | (g << 5) | b;
}

static void fillCarbonFiberSlice(TFT_eSprite &spr, int16_t startY, int16_t sliceH)
{
  static uint8_t tileLum[16][16];
  static bool tileReady = false;
  if (!tileReady)
  {
    for (int y = 0; y < 16; y++)
    {
      for (int x = 0; x < 16; x++)
      {
        int diag = (x + y * 2) & 15;
        int step = (x - y + 32) & 15;

        int cell = ((diag >> 2) + (step >> 2)) & 3;
        bool isHighlightRib = (cell < 2);

        int across = diag & 3;
        int along  = step & 7;

        // Stronger 3D specular ridge + deeper shadow seam so weave pops on ILI9341 LCD
        static const int8_t ribProfile[4]  = {-28, 28, 54, 12};
        static const int8_t archProfile[8] = {-14, 0, 12, 18, 18, 12, 0, -14};
        int8_t fiberSheen = ((x ^ y) & 1) ? 4 : -4;

        int val = (isHighlightRib ? 66 : 36) + ribProfile[across] + archProfile[along] + fiberSheen;
        tileLum[y][x] = (uint8_t)constrain(val, 14, 162);
      }
    }
    tileReady = true;
  }

  for (int16_t y = 0; y < sliceH; y++)
  {
    int16_t screenY = startY + y;
    float dy = ((float)screenY - (DISP_H * 0.48f)) / (DISP_H * 0.56f);
    float dy2 = dy * dy;
    uint8_t ty = (uint8_t)(screenY & 15);

    for (int16_t x = 0; x < DISP_W; x++)
    {
      float dx = ((float)x - (DISP_W * 0.5f)) / (DISP_W * 0.58f);
      float dist2 = dx * dx + dy2;
      int vignette = (int)(dist2 * 22.0f);
      int lum = (int)tileLum[ty][x & 15] - vignette;
      spr.drawPixel(x, y, cfShade565((uint8_t)constrain(lum, 14, 165)));
    }
  }
}

static void fillCarbonFiberScreen(int16_t startY, int16_t height)
{
  const int16_t stripH = 24;
  TFT_eSprite strip(&tft);
  strip.setColorDepth(16);
  if (strip.createSprite(DISP_W, stripH) == nullptr)
  {
    tft.fillRect(0, startY, DISP_W, height, F1_SLATE_BG);
    return;
  }

  for (int16_t y = startY; y < (startY + height); y += stripH)
  {
    int16_t h = min((int16_t)stripH, (int16_t)((startY + height) - y));
    fillCarbonFiberSlice(strip, y, h);
    strip.pushSprite(0, y, 0, 0, DISP_W, h);
  }
  strip.deleteSprite();
}

static String toTitleCaseGp(String raw)
{
  raw.trim();
  raw.replace("FORMULA 1 ", "");
  raw.replace("Formula 1 ", "");
  raw.replace(" GP", " Grand Prix");
  raw.replace(" gp", " Grand Prix");

  bool capNext = true;
  for (unsigned int i = 0; i < raw.length(); i++)
  {
    char c = raw[i];
    if (c == ' ' || c == '-' || c == '(')
    {
      capNext = true;
    }
    else if (capNext)
    {
      raw.setCharAt(i, toupper(c));
      capNext = false;
    }
    else
    {
      raw.setCharAt(i, tolower(c));
    }
  }
  return raw;
}

void drawF1MainCountdown(int days, int hours, int mins, int secs, bool showColon, time_t rawLocal)
{
  const bool big = (DISP_W >= 600);
  const int16_t topH = big ? 44 : 24;
  if (topTimeSprite.width() != DISP_W || topTimeSprite.height() != topH)
  {
    topTimeSprite.setColorDepth(16);
    topTimeSprite.createSprite(DISP_W, topH);
  }

  if (topTimeSprite.width() == DISP_W)
  {
    fillCarbonFiberSlice(topTimeSprite, 0, topH);
    for (int16_t y = 0; y < topH; y++)
    {
      for (int16_t x = 0; x < DISP_W; x++)
      {
        uint16_t bgPix = topTimeSprite.readPixel(x, y);
        topTimeSprite.drawPixel(x, y, tft.alphaBlend(55, TFT_BLACK, bgPix));
      }
    }
    topTimeSprite.drawFastHLine(0, topH - 1, DISP_W, tft.alphaBlend(75, TFT_SILVER, topTimeSprite.readPixel(DISP_W / 2, topH - 1)));

    const int16_t barMidY = topH / 2;
    int rssi = WiFi.RSSI();
    int bars = (WiFi.status() != WL_CONNECTED) ? 0 : ((rssi > -60) ? 4 : ((rssi > -70) ? 3 : ((rssi > -80) ? 2 : 1)));
    for (int b = 0; b < 4; b++)
    {
      int16_t bh = big ? (5 + b * 4) : (3 + b * 2);
      int16_t bw = big ? 5 : 3;
      int16_t bx = (big ? 10 : 5) + (b * (bw + (big ? 2 : 1)));
      int16_t by = barMidY + (big ? 10 : 6) - bh;
      uint16_t barCol = (b < bars) ? F1_SUCCESS : tft.alphaBlend(80, TFT_SILVER, topTimeSprite.readPixel(bx, by));
      topTimeSprite.fillRect(bx, by, bw, bh, barCol);
    }

    struct tm activeTm = {};
    time_t nowUtc = time(nullptr);
    if (isCurrentlyOnHoliday(nowUtc) && hasDestUtcOffset)
    {
      time_t destEp = rawLocal + getEffectiveDestOffsetSec();
      gmtime_r(&destEp, &activeTm);
    }
    else
    {
      localtime_r(&rawLocal, &activeTm);
    }

    char timeOnlyStr[12];
    snprintf(timeOnlyStr, sizeof(timeOnlyStr), "%02d:%02d", activeTm.tm_hour, activeTm.tm_min);

    const uint8_t topFnt = big ? 4 : 2;
    const int16_t timeX = big ? 46 : 27;
    topTimeSprite.setFreeFont(nullptr);
    topTimeSprite.setTextFont(topFnt);
    topTimeSprite.setTextSize(1);
    topTimeSprite.setTextDatum(ML_DATUM);
    topTimeSprite.setTextColor(TFT_BLACK);
    topTimeSprite.drawString(timeOnlyStr, timeX + 1, barMidY + 1, topFnt);
    topTimeSprite.setTextColor(TFT_WHITE);
    topTimeSprite.drawString(timeOnlyStr, timeX, barMidY, topFnt);

    const int16_t gx = DISP_W - (big ? 22 : 13), gy = topH / 2;
    topTimeSprite.drawCircle(gx, gy, 6, TFT_WHITE);
    topTimeSprite.drawCircle(gx, gy, 5, TFT_WHITE);
    topTimeSprite.drawCircle(gx, gy, 2, TFT_WHITE);
    for (int a = 0; a < 8; a++)
    {
      float rad = a * 0.785398f;
      int16_t tx = gx + (int16_t)roundf(cosf(rad) * 8.0f);
      int16_t ty = gy + (int16_t)roundf(sinf(rad) * 8.0f);
      int16_t tx2 = gx + (int16_t)roundf(cosf(rad) * 9.0f);
      int16_t ty2 = gy + (int16_t)roundf(sinf(rad) * 9.0f);
      topTimeSprite.drawPixel(tx, ty, TFT_WHITE);
      topTimeSprite.drawPixel(tx2, ty2, TFT_WHITE);
    }

    topTimeSprite.pushSprite(0, 0);
  }

  // Render 7-segment LEDs in two 34px horizontal strips using pre-allocated countdownFgSprite (320x48 = 30.7 KB)
  const int16_t boxY = big ? 68 : 36;
  const int16_t halfStripH = big ? 66 : 34;

  if (countdownFgSprite.width() != DISP_W || countdownFgSprite.height() < halfStripH)
  {
    countdownFgSprite.setColorDepth(16);
    if (countdownFgSprite.createSprite(DISP_W, big ? 80 : 48) == nullptr)
      return;
  }

  int cDays = constrain(days, 0, 999);
  bool omitSecs = (cDays >= 100);

  const uint16_t activeCol = 0xFEA0;

  static const uint8_t segMap[10] = {
      0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};

  const int16_t dW = big ? 58 : 26;
  const int16_t dH = big ? 84 : 42;
  const int16_t dT = big ? 8 : 4;
  const int16_t pairGap = big ? 12 : 5;
  const int16_t colGap = big ? 34 : 16;

  int numGroups = omitSecs ? 3 : 4;
  int numDigits = omitSecs ? 7 : 8;
  int numInnerGaps = 4;
  int numColons = numGroups - 1;
  const int16_t totalW = (dW * numDigits) + (pairGap * numInnerGaps) + (colGap * numColons);
  const int16_t startX = (DISP_W - totalW) / 2;
  const int16_t dy = 4;

  const int groupCounts[4] = {omitSecs ? 3 : 2, 2, 2, 2};
  const int groupDigits[4][3] = {
      {omitSecs ? (cDays / 100) : ((cDays / 10) % 10),
       omitSecs ? ((cDays / 10) % 10) : (cDays % 10),
       cDays % 10},
      {hours / 10, hours % 10, 0},
      {mins / 10,  mins % 10,  0},
      {secs / 10,  secs % 10,  0}};
  const char *unitLbls[4] = {"DAYS", "HRS", "MINS", "SECS"};

  for (int strip = 0; strip < 2; strip++)
  {
    int16_t yOff = strip * halfStripH;
    fillCarbonFiberSlice(countdownFgSprite, boxY + yOff, halfStripH);

    auto drawDigit = [&](int16_t x, int16_t y, int16_t w, int16_t h, int16_t t, int val) {
      uint8_t mask = (val >= 0 && val <= 9) ? segMap[val] : 0;
      int16_t halfH = h / 2;
      auto seg = [&](uint8_t bit, int16_t sx, int16_t sy, int16_t sw, int16_t sh) {
        if (!(mask & bit))
          return;
        int16_t localY = sy - yOff;
        if (localY + sh <= 0 || localY >= halfStripH)
          return;
        countdownFgSprite.fillRoundRect(sx, localY, sw, sh, 1, activeCol);
      };
      seg(0x01, x + 2,     y,                 w - 4, t);
      seg(0x02, x + w - t, y + 2,             t,     halfH - 2);
      seg(0x04, x + w - t, y + halfH + 1,     t,     halfH - 2);
      seg(0x08, x + 2,     y + h - t,         w - 4, t);
      seg(0x10, x,         y + halfH + 1,     t,     halfH - 2);
      seg(0x20, x,         y + 2,             t,     halfH - 2);
      seg(0x40, x + 2,     y + halfH - t / 2, w - 4, t);
    };

    countdownFgSprite.setFreeFont(nullptr);
    countdownFgSprite.setTextFont(big ? 4 : 2);
    countdownFgSprite.setTextSize(1);
    countdownFgSprite.setTextDatum(TC_DATUM);

    int16_t cx = startX;
    for (int p = 0; p < numGroups; p++)
    {
      int16_t groupStart = cx;
      int gCnt = groupCounts[p];
      for (int d = 0; d < gCnt; d++)
      {
        drawDigit(cx, dy, dW, dH, dT, groupDigits[p][d]);
        cx += dW;
        if (d < gCnt - 1)
          cx += pairGap;
      }

      if (strip == 1)
      {
        int16_t groupMid = (groupStart + cx) / 2;
        countdownFgSprite.setTextColor(TFT_SILVER);
        countdownFgSprite.drawString(unitLbls[p], groupMid, (dy + dH + 5) - yOff, 2);
      }

      if (p < numGroups - 1)
      {
        int16_t dotX = cx + (colGap / 2);
        auto drawDot = [&](int16_t dotY) {
          if (!showColon)
            return;
          int16_t localY = dotY - yOff;
          if (localY + 4 <= 0 || localY >= halfStripH)
            return;
          countdownFgSprite.fillRect(dotX - 2, localY, 4, 4, activeCol);
        };
        drawDot(dy + 12);
        drawDot(dy + 27);
        cx += colGap;
      }
    }

    countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, DISP_W, halfStripH);
  }
}

static String localityToCountryGp(const String &loc)
{
  String l = loc;
  l.toLowerCase();
  if (l.indexOf("melbourne") >= 0)   return "Australian Grand Prix";
  if (l.indexOf("shanghai") >= 0)    return "Chinese Grand Prix";
  if (l.indexOf("suzuka") >= 0)      return "Japanese Grand Prix";
  if (l.indexOf("sakhir") >= 0)      return "Bahrain Grand Prix";
  if (l.indexOf("jeddah") >= 0)      return "Saudi Arabian Grand Prix";
  if (l.indexOf("miami") >= 0)       return "Miami Grand Prix";
  if (l.indexOf("imola") >= 0)       return "Emilia Romagna Grand Prix";
  if (l.indexOf("monte") >= 0)       return "Monaco Grand Prix";
  if (l.indexOf("montreal") >= 0)    return "Canadian Grand Prix";
  if (l.indexOf("barcelona") >= 0)   return "Spanish Grand Prix";
  if (l.indexOf("spielberg") >= 0)   return "Austrian Grand Prix";
  if (l.indexOf("silverstone") >= 0) return "British Grand Prix";
  if (l.indexOf("spa") >= 0)         return "Belgian Grand Prix";
  if (l.indexOf("budapest") >= 0)    return "Hungarian Grand Prix";
  if (l.indexOf("zandvoort") >= 0)   return "Dutch Grand Prix";
  if (l.indexOf("monza") >= 0)       return "Italian Grand Prix";
  if (l.indexOf("madrid") >= 0)      return "Spanish Grand Prix";
  if (l.indexOf("portim") >= 0)      return "Portuguese Grand Prix";
  if (l.indexOf("istanbul") >= 0)    return "Turkish Grand Prix";
  if (l.indexOf("baku") >= 0)        return "Azerbaijan Grand Prix";
  if (l.indexOf("singapore") >= 0)   return "Singapore Grand Prix";
  if (l.indexOf("austin") >= 0)      return "United States Grand Prix";
  if (l.indexOf("mexico") >= 0)      return "Mexico City Grand Prix";
  if (l.indexOf("paulo") >= 0)       return "Sao Paulo Grand Prix";
  if (l.indexOf("las vegas") >= 0)   return "Las Vegas Grand Prix";
  if (l.indexOf("lusail") >= 0 || l.indexOf("doha") >= 0) return "Qatar Grand Prix";
  if (l.indexOf("abu dhabi") >= 0 || l.indexOf("yas") >= 0) return "Abu Dhabi Grand Prix";
  return loc + " Grand Prix";
}
void drawF1RoundPanel()
{
  F1SessionInfo nextSess = {};
  String gpTitle, locName, countryName;
  int rnd = 0, ssn = 2026;
  getNextF1Session(nextSess, gpTitle, locName, rnd, ssn);
  time_t raceEp = 0;
  time_t nowUtc = time(nullptr);
  int calCount = 0;
  int activeCalIdx = -1;

  taskENTER_CRITICAL(&gF1Mux);
  calCount = gF1CalendarCount;
  countryName = gF1Country;
  if (gF1SessionCount > 0 && gF1Sessions[gF1SessionCount - 1].valid)
  {
    raceEp = gF1Sessions[gF1SessionCount - 1].epochUtc;
  }

  if (gSelectedF1Round >= 0 && gSelectedF1Round < calCount)
  {
    activeCalIdx = gSelectedF1Round;
  }
  else
  {
    for (int i = 0; i < calCount; i++)
    {
      if (gF1Calendar[i].season == ssn && gF1Calendar[i].round == rnd)
      {
        activeCalIdx = i;
        gSelectedF1Round = i;
        break;
      }
    }
    if (activeCalIdx < 0 && calCount > 0)
    {
      for (int i = 0; i < calCount; i++)
      {
        if ((gF1Calendar[i].raceEpochUtc + 14400L) >= nowUtc)
        {
          activeCalIdx = i;
          gSelectedF1Round = i;
          break;
        }
      }
      if (activeCalIdx < 0)
      {
        activeCalIdx = calCount - 1;
        gSelectedF1Round = activeCalIdx;
      }
    }
  }

  if (activeCalIdx >= 0 && activeCalIdx < calCount)
  {
    String calGp = String(gF1Calendar[activeCalIdx].raceName);
    String calCountry = String(gF1Calendar[activeCalIdx].country);
    locName = String(gF1Calendar[activeCalIdx].locality);
    rnd     = gF1Calendar[activeCalIdx].round;
    ssn     = gF1Calendar[activeCalIdx].season;
    raceEp  = gF1Calendar[activeCalIdx].raceEpochUtc;

    if (calGp.length() > 0)
      gpTitle = calGp;
    else if (calCountry.length() > 0)
      gpTitle = calCountry + " Grand Prix";
    else
      gpTitle = localityToCountryGp(locName);
  }
  else if (gpTitle.length() == 0 && locName.length() > 0)
  {
    gpTitle = (countryName.length() > 0) ? (countryName + " Grand Prix") : localityToCountryGp(locName);
  }
  taskEXIT_CRITICAL(&gF1Mux);

  if (gpTitle.length() > 0 &&
      !gpTitle.endsWith("Grand Prix") &&
      !gpTitle.endsWith("GP") &&
      gpTitle.indexOf("Testing") < 0)
  {
    gpTitle += " Grand Prix";
  }

  bool canGoPrev = (activeCalIdx > 0);
  bool canGoNext = (activeCalIdx >= 0 && activeCalIdx < (calCount - 1));

  const bool big = (DISP_W >= 600);
  const int16_t cardX = big ? 20 : 8, cardY = big ? 224 : 112, cardW = DISP_W - (cardX * 2), cardH = big ? 92 : 48;
  const int16_t halfH = cardH / 2;

  if (countdownFgSprite.width() != DISP_W || countdownFgSprite.height() < halfH)
  {
    topTimeSprite.deleteSprite();
    countdownFgSprite.setColorDepth(16);
    if (countdownFgSprite.createSprite(DISP_W, big ? 64 : 34) == nullptr)
      return;
  }

  const int16_t maxTitleW = cardW - 52;
  String gpClean = toTitleCaseGp(gpTitle);
  if (gpClean.length() == 0)
    gpClean = f1FetchInProgress ? "Syncing F1 Schedule..." : "Formula 1 World Championship";

  while (gpClean.length() > 10 && countdownFgSprite.textWidth(gpClean, 2) > maxTitleW)
  {
    gpClean.remove(gpClean.length() - 1);
  }

  String raceDateStr = "";
  if (raceEp > 0)
  {
    const char *days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    const char *mons[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                          "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    struct tm rTm = {};
    getActiveF1Tm(raceEp, rTm);
    char dBuf[20];
    snprintf(dBuf, sizeof(dBuf), "%s %02d %s %02d",
             days[constrain(rTm.tm_wday, 0, 6)],
             rTm.tm_mday,
             mons[constrain(rTm.tm_mon, 0, 11)],
             (rTm.tm_year + 1900) % 100);
    raceDateStr = String(dBuf);
  }

  String cityStr = locName;
  if (cityStr.startsWith("Spa-Francorchamp"))
    cityStr = "Spa";

  String suffix = "";
  if (rnd >= 0 && raceDateStr.length() > 0)
    suffix = " | R" + String(rnd) + " | " + raceDateStr;
  else if (rnd >= 0)
    suffix = " | Round " + String(rnd);

  String subLine = "";
  if (cityStr.length() > 0)
  {
    while (cityStr.length() > 6 && countdownFgSprite.textWidth(cityStr + suffix, 2) > maxTitleW)
    {
      cityStr.remove(cityStr.length() - 1);
    }
    subLine = cityStr + suffix;
  }
  else
  {
    subLine = "Season " + String(ssn);
  }

  for (int half = 0; half < 2; half++)
  {
    int16_t yOff = half * halfH;
    fillCarbonFiberSlice(countdownFgSprite, cardY + yOff, halfH);

    int16_t pyStart = (half == 0) ? 1 : 0;
    int16_t pyEnd   = (half == 0) ? halfH : (halfH - 1);
    for (int16_t py = pyStart; py < pyEnd; py++)
    {
      for (int16_t px = cardX + 1; px < cardX + cardW - 1; px++)
      {
        uint16_t bg = countdownFgSprite.readPixel(px, py);
        countdownFgSprite.drawPixel(px, py, tft.alphaBlend(135, TFT_BLACK, bg));
      }
    }
    countdownFgSprite.drawRoundRect(cardX, -yOff, cardW, cardH, 8, 0x7BEF);

    if (canGoPrev)
    {
      int16_t ax = cardX + 14, ay = (cardH / 2) - yOff;
      countdownFgSprite.fillTriangle(ax - 5, ay, ax + 3, ay - 7, ax + 3, ay + 7, TFT_GOLD);
    }
    if (canGoNext)
    {
      int16_t ax = cardX + cardW - 14, ay = (cardH / 2) - yOff;
      countdownFgSprite.fillTriangle(ax + 5, ay, ax - 3, ay - 7, ax - 3, ay + 7, TFT_GOLD);
    }

    countdownFgSprite.setFreeFont(nullptr);
    countdownFgSprite.setTextFont(big ? 4 : 2);
    countdownFgSprite.setTextSize(1);
    countdownFgSprite.setTextDatum(MC_DATUM);
    countdownFgSprite.setTextColor(TFT_WHITE);
    countdownFgSprite.drawString(gpClean, DISP_W / 2, (big ? 28 : 15) - yOff, big ? 4 : 2);

    countdownFgSprite.setTextColor(TFT_GOLD);
    countdownFgSprite.drawString(subLine, DISP_W / 2, (big ? 62 : 33) - yOff, big ? 4 : 2);

    countdownFgSprite.pushSprite(0, cardY + yOff, 0, 0, DISP_W, halfH);
  }

  tft.setTextDatum(TL_DATUM);
  drawF1WeekendStrip(big ? 332 : 168, big ? 132 : 64, nowUtc);
}

void drawF1MainStatic()
{
  gF1MainScreenDrawn = true;
  fillCarbonFiberScreen(0, DISP_H);
  drawF1RoundPanel();
}


time_t getSelectedF1TargetEpoch(time_t nowUtc)
{
  time_t targetEp = 0;
  taskENTER_CRITICAL(&gF1Mux);
  if (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount)
  {
    int sCnt = gF1Calendar[gSelectedF1Round].sessionCount;
    for (int i = 0; i < sCnt; i++)
    {
      if (gF1Calendar[gSelectedF1Round].sessions[i].valid &&
          gF1Calendar[gSelectedF1Round].sessions[i].epochUtc > nowUtc)
      {
        targetEp = gF1Calendar[gSelectedF1Round].sessions[i].epochUtc;
        break;
      }
    }
    if (targetEp == 0)
    {
      targetEp = gF1Calendar[gSelectedF1Round].raceEpochUtc;
    }
  }
  else
  {
    for (int i = 0; i < gF1SessionCount; i++)
    {
      if (gF1Sessions[i].valid && gF1Sessions[i].epochUtc > nowUtc)
      {
        targetEp = gF1Sessions[i].epochUtc;
        break;
      }
    }
  }
  taskEXIT_CRITICAL(&gF1Mux);
  return targetEp;
}

static void drawHubBottomBar(int activeTab, int pageOffset, int totalItems)
{
  const bool big = (DISP_W >= 600);
  const int16_t footY = DISP_H - (big ? 74 : 46);
  const int16_t btnY = footY + (big ? 12 : 4);
  const int16_t btnH = big ? 52 : 34;
  const int16_t pgW = big ? 110 : 64;
  const int16_t padX = big ? 20 : 10;
  const int16_t gap = big ? 16 : 8;
  const int16_t backW = DISP_W - (padX * 2) - (pgW * 2) - (gap * 2);
  const int16_t backX = padX + pgW + gap;
  const int16_t nextX = backX + backW + gap;
  tft.fillRect(0, footY, DISP_W, DISP_H - footY, F1_BG);

  int totalPages = (totalItems > 0) ? ((totalItems + 4) / 5) : 1;
  bool showPager = ((activeTab == 0 || activeTab == 3) && totalPages > 1);

  if (showPager)
  {
    bool hasPrev = (pageOffset > 0);
    bool hasNext = (pageOffset < totalPages - 1);

    drawModernButton(padX, btnY, pgW, btnH, "<",
                     hasPrev ? F1_CARD : F1_BG,
                     hasPrev ? F1_ACCENT : F1_BORDER,
                     hasPrev ? TFT_WHITE : F1_TEXT_MUTED);

    drawModernButton(backX, btnY, backW, btnH, "Back",
                     F1_CARD, F1_BORDER, TFT_WHITE);

    drawModernButton(nextX, btnY, pgW, btnH, ">",
                     hasNext ? F1_CARD : F1_BG,
                     hasNext ? F1_ACCENT : F1_BORDER,
                     hasNext ? TFT_WHITE : F1_TEXT_MUTED);
  }
  else
  {
    drawModernButton(backX, btnY, backW, btnH, "Back", F1_CARD, F1_BORDER, TFT_WHITE);
  }
}
static void renderF1HubPage(int activeTab, int pageOffset)
{
  int rnd = 0, ssn = 2026, calCountSnap = 0, resCountSnap = 0;
  bool isPastRace = false;
  time_t nowUtc = time(nullptr);

  taskENTER_CRITICAL(&gF1Mux);
  rnd = gF1Round;
  ssn = gF1Season;
  calCountSnap = gF1CalendarCount;
  if (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount)
  {
    const F1RaceCalendarItem &item = gF1Calendar[gSelectedF1Round];
    rnd = item.round;
    ssn = item.season;
    isPastRace = (nowUtc > 1700000000L && item.raceEpochUtc > 0 && (item.raceEpochUtc + 14400L) < nowUtc);
  }
  else if (gF1SessionCount > 0 && gF1Sessions[gF1SessionCount - 1].valid &&
           (gF1Sessions[gF1SessionCount - 1].epochUtc + 14400L) < nowUtc)
  {
    isPastRace = true;
  }

  int cIdx = findCachedRoundResultsIdx(ssn, rnd);
  if (cIdx >= 0)
    resCountSnap = gF1ResultsCache[cIdx].count;
  taskEXIT_CRITICAL(&gF1Mux);

  int pagerItemCount = (activeTab == 3) ? calCountSnap : ((activeTab == 0 && isPastRace) ? resCountSnap : 0);
  int totalPages = (pagerItemCount > 0) ? ((pagerItemCount + 4) / 5) : 1;
  if (pageOffset >= totalPages)
    pageOffset = 0;

  String headerBadge;
  if ((activeTab == 3 || (activeTab == 0 && isPastRace)) && pagerItemCount > 0)
    headerBadge = "Pg " + String(pageOffset + 1) + "/" + String(totalPages);
  else if (rnd > 0)
    headerBadge = "R" + String(rnd) + " | " + String(ssn);
  else
    headerBadge = String(ssn);

  drawModernHeader("Formula 1", headerBadge.c_str());

  const bool big = (DISP_W >= 600);
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 46);
  tft.fillRect(0, hdrH + 2, DISP_W, footY - hdrH - 2, F1_BG);

  const char *tabNames[] = {isPastRace ? "Results" : "Weekend", "Drivers", "Teams", "Calendar"};
  const int16_t tabX = big ? 20 : 10, tabY = hdrH + (big ? 10 : 6), tabGap = big ? 12 : 4;
  const int16_t tabW = (DISP_W - (tabX * 2) - (tabGap * 3)) / 4;
  const int16_t tabH = big ? 44 : 26;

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

  const int16_t cardX = tabX, cardY = tabY + tabH + (big ? 12 : 5), cardW = DISP_W - (tabX * 2), cardH = footY - cardY - (big ? 12 : 7);
  tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, F1_CARD);
  tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, F1_BORDER);

  const uint8_t hubFnt = big ? 4 : 2;
  const int16_t rowStep = big ? 46 : 22;
  const int16_t rowTop = cardY + (big ? 32 : 15);
  const int16_t hlH = big ? 38 : 19;

  if (activeTab == 0 && isPastRace)
  {
    F1RaceResultItem *resSnap = new F1RaceResultItem[MAX_F1_RESULTS]();
    int resCount = 0;
    taskENTER_CRITICAL(&gF1Mux);
    int cacheSlot = findCachedRoundResultsIdx(ssn, rnd);
    if (cacheSlot >= 0)
    {
      resCount = gF1ResultsCache[cacheSlot].count;
      for (int i = 0; i < resCount && i < MAX_F1_RESULTS; i++)
        resSnap[i] = gF1ResultsCache[cacheSlot].items[i];
    }
    taskEXIT_CRITICAL(&gF1Mux);

    if (resCount == 0)
    {
      delete[] resSnap;
      requestF1RaceResults(ssn, rnd);
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading Race Results..." : "No results available", DISP_W / 2, cardY + (cardH / 2), hubFnt);
      tft.setTextDatum(TL_DATUM);
      drawHubBottomBar(activeTab, pageOffset, 0);
      return;
    }

    int startIdx = pageOffset * 5;
    if (startIdx >= resCount)
      startIdx = 0;

    for (int i = 0; i < 5 && (startIdx + i) < resCount; i++)
    {
      int idx = startIdx + i;
      int16_t ry = rowTop + (i * rowStep);
      bool isWinner = (idx == 0);

      if (isWinner)
        tft.fillRoundRect(cardX + 8, ry - (hlH / 2), cardW - 16, hlH, 5, 0x0A4F);

      uint16_t rowBg = isWinner ? 0x0A4F : F1_CARD;
      tft.fillRect(cardX + (big ? 16 : 10), ry - (big ? 12 : 6), big ? 5 : 3, big ? 24 : 13, teamIdToColor(resSnap[idx].teamId));

      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(isWinner ? TFT_GOLD : F1_TEXT_MUTED, rowBg);
      tft.drawString(String(resSnap[idx].posText) + ".", cardX + (big ? 28 : 17), ry, hubFnt);

      String drvName = String(resSnap[idx].name);
      if (!big && drvName.length() > 11)
        drvName = drvName.substring(0, 11);
      tft.setTextColor(TFT_WHITE, rowBg);
      tft.drawString(drvName, cardX + (big ? 84 : 42), ry, hubFnt);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(isWinner ? F1_SUCCESS : TFT_SILVER, rowBg);
      tft.drawString(resSnap[idx].gapOrStatus, cardX + cardW - (big ? 96 : 44), ry, hubFnt);

      tft.setTextColor(resSnap[idx].points > 0 ? TFT_GOLD : F1_TEXT_MUTED, rowBg);
      tft.drawString(String(resSnap[idx].points) + "p", cardX + cardW - (big ? 18 : 10), ry, hubFnt);
    }

    delete[] resSnap;
  }
  else if (activeTab == 0)
  {
    F1SessionInfo snap[5] = {};
    int count = 0;
    String gpName, locName;
    taskENTER_CRITICAL(&gF1Mux);
    if (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount)
    {
      const F1RaceCalendarItem &item = gF1Calendar[gSelectedF1Round];
      gpName = (strlen(item.raceName) > 0) ? String(item.raceName) : localityToCountryGp(String(item.locality));
      locName = String(item.locality);
      if (item.sessionCount > 0)
      {
        count = item.sessionCount;
        for (int i = 0; i < 5; i++)
          snap[i] = item.sessions[i];
      }
      else if (item.raceEpochUtc > 0)
      {
        snap[0].valid = true;
        strlcpy(snap[0].shortName, "RACE", sizeof(snap[0].shortName));
        strlcpy(snap[0].fullName, "Grand Prix", sizeof(snap[0].fullName));
        snap[0].epochUtc = item.raceEpochUtc;
        count = 1;
      }
    }
    else
    {
      count = gF1SessionCount;
      gpName = gF1RaceName;
      locName = gF1Locality;
      for (int i = 0; i < 5; i++)
        snap[i] = gF1Sessions[i];
    }
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading F1 schedule..." : "No schedule loaded", DISP_W / 2, cardY + (cardH / 2), hubFnt);
      tft.setTextDatum(TL_DATUM);
      drawHubBottomBar(activeTab, pageOffset, 0);
      return;
    }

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
    String titleLine = toTitleCaseGp(gpName) + (locName.length() > 0 ? (" (" + locName + ")") : "");
    while (titleLine.length() > 10 && tft.textWidth(titleLine, hubFnt) > (cardW - 28))
    {
      titleLine.remove(titleLine.length() - 1);
    }
    tft.drawString(titleLine, cardX + (big ? 18 : 10), cardY + (big ? 22 : 12), hubFnt);

    const int16_t sessStep = big ? 42 : 19;
    for (int i = 0; i < count && i < 5; i++)
    {
      int16_t ry = cardY + (big ? 58 : 30) + (i * sessStep);
      bool isNext = (i == nextIdx);
      bool isDone = (snap[i].epochUtc <= nowUtc && !isNext);

      if (isNext)
        tft.fillRoundRect(cardX + 8, ry - (big ? 16 : 8), cardW - 16, big ? 32 : 17, 5, 0x0A4F);

      uint16_t bg = isNext ? 0x0A4F : F1_CARD;
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(isNext ? TFT_WHITE : (isDone ? F1_TEXT_MUTED : TFT_SILVER), bg);
      tft.drawString(snap[i].fullName, cardX + (big ? 20 : 12), ry, hubFnt);

      char dtBuf[20];
      formatEpochLocal(snap[i].epochUtc, dtBuf, sizeof(dtBuf), false, true);
      tft.drawString(dtBuf, cardX + (big ? 260 : 112), ry, hubFnt);

      tft.setTextDatum(MC_DATUM);
      if (isNext)
      {
        int16_t bW = big ? 96 : 48, bH = big ? 26 : 15;
        tft.fillRoundRect(cardX + cardW - bW - (big ? 18 : 10), ry - (bH / 2), bW, bH, 5, F1_SUCCESS);
        tft.setTextColor(TFT_BLACK, F1_SUCCESS);
        tft.drawString("NEXT", cardX + cardW - (bW / 2) - (big ? 18 : 10), ry, 2);
      }
      else if (isDone)
      {
        tft.setTextColor(F1_TEXT_MUTED, bg);
        tft.drawString("Done", cardX + cardW - (big ? 66 : 34), ry, hubFnt);
      }
    }
  }
  else if (activeTab == 1)
  {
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
      tft.drawString(f1FetchInProgress ? "Loading Drivers..." : "No standings available", DISP_W / 2, cardY + (cardH / 2), hubFnt);
      tft.setTextDatum(TL_DATUM);
      drawHubBottomBar(activeTab, pageOffset, 0);
      return;
    }

    const int16_t midX = DISP_W / 2;
    const int16_t colW = (cardW - 16) / 2;
    tft.drawFastVLine(midX, cardY + 10, cardH - 20, F1_BORDER);
    for (int i = 0; i < count && i < 10; i++)
    {
      int col = i / 5;
      int row = i % 5;
      int16_t rx = cardX + (big ? 16 : 8) + (col * colW);
      int16_t ry = rowTop + (row * rowStep);

      tft.fillRect(rx, ry - (big ? 12 : 6), big ? 5 : 3, big ? 24 : 13, teamIdToColor(snap[i].teamId));
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(String(snap[i].pos) + ".", rx + (big ? 14 : 7), ry, hubFnt);

      const char *lbl = (big && strlen(snap[i].name) > 0) ? snap[i].name : ((strlen(snap[i].code) > 0) ? snap[i].code : snap[i].name);
      tft.setTextColor(TFT_WHITE, F1_CARD);
      tft.drawString(lbl, rx + (big ? 58 : 28), ry, hubFnt);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, F1_CARD);
      tft.drawString(String(snap[i].points) + "p", rx + colW - (big ? 24 : 10), ry, hubFnt);
    }
  }
  else if (activeTab == 2)
  {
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
      tft.drawString(f1FetchInProgress ? "Loading Teams..." : "No team standings", DISP_W / 2, cardY + (cardH / 2), hubFnt);
      tft.setTextDatum(TL_DATUM);
      drawHubBottomBar(activeTab, pageOffset, 0);
      return;
    }

    const int16_t midX = DISP_W / 2;
    const int16_t colW = (cardW - 16) / 2;
    tft.drawFastVLine(midX, cardY + 10, cardH - 20, F1_BORDER);
    for (int i = 0; i < count && i < 10; i++)
    {
      int col = i / 5;
      int row = i % 5;
      int16_t rx = cardX + (big ? 16 : 8) + (col * colW);
      int16_t ry = rowTop + (row * rowStep);

      tft.fillRect(rx, ry - (big ? 12 : 6), big ? 5 : 3, big ? 24 : 13, teamIdToColor(snap[i].teamId));
      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString(String(snap[i].pos) + ".", rx + (big ? 14 : 7), ry, hubFnt);

      String tName = String(snap[i].name);
      tName.replace(" F1 Team", "");
      tName.replace("Aston Martin", "Aston");
      int maxChars = big ? 15 : 10;
      if ((int)tName.length() > maxChars)
        tName = tName.substring(0, maxChars);
      tft.setTextColor(TFT_WHITE, F1_CARD);
      tft.drawString(tName, rx + (big ? 58 : 27), ry, hubFnt);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, F1_CARD);
      tft.drawString(String(snap[i].points) + "p", rx + colW - (big ? 24 : 10), ry, hubFnt);
    }
  }
  else
  {
    F1RaceCalendarItem *snap = new F1RaceCalendarItem[MAX_F1_CALENDAR]();
    if (!snap)
      return;

    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1CalendarCount;
    for (int i = 0; i < MAX_F1_CALENDAR; i++)
      snap[i] = gF1Calendar[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      delete[] snap;
      tft.setTextDatum(MC_DATUM);
      tft.setTextColor(TFT_GOLD, F1_CARD);
      tft.drawString(f1FetchInProgress ? "Loading Calendar..." : "Calendar Not Published Yet", DISP_W / 2, cardY + (cardH / 2) - (big ? 20 : 10), hubFnt);
      tft.setTextColor(F1_TEXT_MUTED, F1_CARD);
      tft.drawString("Will auto-populate once schedule updates", DISP_W / 2, cardY + (cardH / 2) + (big ? 20 : 12), 2);
      tft.setTextDatum(TL_DATUM);
      drawHubBottomBar(activeTab, pageOffset, 0);
      return;
    }

    int startIdx = pageOffset * 5;
    if (startIdx >= count)
      startIdx = 0;

    for (int i = 0; i < 5 && (startIdx + i) < count; i++)
    {
      int idx = startIdx + i;
      int16_t ry = rowTop + (i * rowStep);
      bool isSel = (idx == gSelectedF1Round);

      if (isSel)
        tft.fillRoundRect(cardX + 8, ry - (hlH / 2), cardW - 16, hlH, 5, 0x0A4F);

      uint16_t rowBg = isSel ? 0x0A4F : F1_CARD;

      tft.setTextDatum(ML_DATUM);
      tft.setTextColor(isSel ? F1_SUCCESS : F1_TEXT_MUTED, rowBg);
      tft.drawString("R" + String(snap[idx].round), cardX + (big ? 18 : 12), ry, hubFnt);

      String gpShort = String(snap[idx].raceName);
      if (gpShort.length() == 0)
        gpShort = localityToCountryGp(String(snap[idx].locality));
      gpShort = toTitleCaseGp(gpShort);
      gpShort.replace(" Grand Prix", "");

      String city = String(snap[idx].locality);
      String fullLabel = (city.length() > 0 && !gpShort.equalsIgnoreCase(city))
                             ? (gpShort + " - " + city)
                             : gpShort;

      const int16_t maxLabelW = cardW - (big ? 210 : 110);
      while (fullLabel.length() > 8 && tft.textWidth(fullLabel, hubFnt) > maxLabelW)
      {
        fullLabel.remove(fullLabel.length() - 1);
      }

      tft.setTextColor(isSel ? TFT_WHITE : TFT_SILVER, rowBg);
      tft.drawString(fullLabel, cardX + (big ? 86 : 44), ry, hubFnt);

      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, rowBg);
      tft.drawString(snap[idx].dateShort, cardX + cardW - (big ? 18 : 12), ry, hubFnt);
    }

    delete[] snap;
  }

  tft.setTextDatum(TL_DATUM);
  drawHubBottomBar(activeTab, pageOffset, pagerItemCount);
}
void openF1HubScreen()
{
  topTimeSprite.deleteSprite();
  countdownFgSprite.deleteSprite();

  tft.fillScreen(F1_BG);

  int activeTab = 0;
  int pageOffset = 0;
  renderF1HubPage(activeTab, pageOffset);

  bool needFullHubFetch = false;
  taskENTER_CRITICAL(&gF1Mux);
  needFullHubFetch = (gF1CalendarCount == 0 || gF1DriverCount == 0);
  taskEXIT_CRITICAL(&gF1Mux);

  if (!f1FetchInProgress && needFullHubFetch)
  {
    startBackgroundF1Fetch(true);
  }

  bool wasTouching = true;
  uint16_t tx, ty;
  unsigned long openedMs = millis();

  while (true)
  {
    otaServer.handleClient();
    LcarsAudio::update();

    if (f1ReadyToDraw)
    {
      f1ReadyToDraw = false;
      renderF1HubPage(activeTab, pageOffset);
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching)
    {
      openedMs = millis();

      const bool big = (DISP_W >= 600);
      const int16_t hdrH = big ? 48 : 28;
      const int16_t footY = DISP_H - (big ? 74 : 46);
      const int16_t tabY0 = hdrH + (big ? 8 : 4);
      const int16_t tabY1 = tabY0 + (big ? 48 : 30);
      if (ty >= tabY0 && ty <= tabY1)
      {
        const int16_t tabX = big ? 20 : 10, tabGap = big ? 12 : 4;
        const int16_t tabW = (DISP_W - (tabX * 2) - (tabGap * 3)) / 4;
        for (int t = 0; t < 4; t++)
        {
          int16_t x0 = tabX + t * (tabW + tabGap);
          if (tx >= x0 && tx <= (x0 + tabW))
          {
            if (activeTab != t)
            {
              activeTab = t;
              pageOffset = 0;
              playBeep(980, 40);
              renderF1HubPage(activeTab, pageOffset);
            }
            break;
          }
        }
      }
      else if (ty >= footY && ty <= DISP_H)
      {
        int totalItems = 0;
        time_t nowUtc = time(nullptr);
        taskENTER_CRITICAL(&gF1Mux);
        if (activeTab == 3)
        {
          totalItems = gF1CalendarCount;
        }
        else if (activeTab == 0)
        {
          int rnd = gF1Round, ssn = gF1Season;
          bool isPast = false;
          if (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount)
          {
            rnd = gF1Calendar[gSelectedF1Round].round;
            ssn = gF1Calendar[gSelectedF1Round].season;
            isPast = (nowUtc > 1700000000L && (gF1Calendar[gSelectedF1Round].raceEpochUtc + 14400L) < nowUtc);
          }
          if (isPast)
          {
            int cIdx = findCachedRoundResultsIdx(ssn, rnd);
            if (cIdx >= 0)
              totalItems = gF1ResultsCache[cIdx].count;
          }
        }
        taskEXIT_CRITICAL(&gF1Mux);

        int totalPages = (totalItems > 0) ? ((totalItems + 4) / 5) : 1;

        const int16_t pgW = big ? 110 : 64, padX = big ? 20 : 10, gap = big ? 16 : 8;
        const int16_t backW = DISP_W - (padX * 2) - (pgW * 2) - (gap * 2);
        const int16_t backX = padX + pgW + gap;
        const int16_t nextX = backX + backW + gap;
        if ((activeTab == 0 || activeTab == 3) && totalPages > 1 && tx >= padX && tx <= (padX + pgW))
        {
          if (pageOffset > 0)
          {
            pageOffset--;
            playBeep(880, 40);
            renderF1HubPage(activeTab, pageOffset);
          }
        }
        else if ((activeTab == 0 || activeTab == 3) && totalPages > 1 && tx >= nextX && tx <= (nextX + pgW))
        {
          if (pageOffset < totalPages - 1)
          {
            pageOffset++;
            playBeep(1047, 40);
            renderF1HubPage(activeTab, pageOffset);
          }
        }
        else if (tx >= backX && tx <= (backX + backW))
        {
          playBeep(880, 50);
          break;
        }
      }
    }

    if (millis() - openedMs >= 45000UL)
      break;

    wasTouching = touching;
    delay(25);
  }

  initSprites();
}

bool stepSelectedF1Round(int delta)
{
  bool changed = false;
  taskENTER_CRITICAL(&gF1Mux);
  if (gF1CalendarCount > 0)
  {
    int cur = (gSelectedF1Round >= 0 && gSelectedF1Round < gF1CalendarCount) ? gSelectedF1Round : 0;
    int nxt = cur + delta;
    if (nxt >= 0 && nxt < gF1CalendarCount)
    {
      gSelectedF1Round = nxt;
      changed = true;
    }
  }
  taskEXIT_CRITICAL(&gF1Mux);
  return changed;
}

bool hasF1ScheduleLoaded()
{
  bool loaded = false;
  taskENTER_CRITICAL(&gF1Mux);
  loaded = (gF1SessionCount > 0 || gF1CalendarCount > 0);
  taskEXIT_CRITICAL(&gF1Mux);
  return loaded;
}

bool hasF1CalendarLoaded()
{
  bool ok = false;
  taskENTER_CRITICAL(&gF1Mux);
  ok = (gF1CalendarCount > 0);
  taskEXIT_CRITICAL(&gF1Mux);
  return ok;
}

void updateF1SplashProgress()
{
  if (gF1MainScreenDrawn)
    return;

  char msgSnap[40];
  uint8_t pctSnap = 0;
  taskENTER_CRITICAL(&gF1Mux);
  strlcpy(msgSnap, gF1SplashStatus, sizeof(msgSnap));
  pctSnap = gF1SplashPct;
  taskEXIT_CRITICAL(&gF1Mux);

  const bool big = (DISP_W >= 600); const int16_t cardW = big ? 480 : 252, cardH = big ? 220 : 124; const int16_t cardX = (DISP_W - cardW) / 2, cardY = (DISP_H - cardH) / 2;
  const int16_t stripY = cardY + (big ? 156 : 90);
  const int16_t stripH = 28;

  TFT_eSprite strip(&tft);
  strip.setColorDepth(16);
  if (strip.createSprite(DISP_W, stripH) == nullptr)
    return;

  fillCarbonFiberSlice(strip, stripY, stripH);
  for (int16_t py = 0; py < stripH; py++)
  {
    for (int16_t px = cardX + 1; px < (cardX + cardW - 1); px++)
    {
      strip.drawPixel(px, py, tft.alphaBlend(145, TFT_BLACK, strip.readPixel(px, py)));
    }
  }

  // Preserve left & right red card border lines across this strip
  strip.drawFastVLine(cardX, 0, stripH, F1_DANGER);
  strip.drawFastVLine(cardX + cardW - 1, 0, stripH, F1_DANGER);

  // Status label
  strip.setFreeFont(nullptr);
  strip.setTextFont(2);
  strip.setTextSize(1);
  strip.setTextDatum(MC_DATUM);
  strip.setTextColor(F1_SUCCESS);
  strip.drawString(msgSnap, DISP_W / 2, 8, 2);

  // Progress bar track & fill
  const int16_t barW = 200, barH = 6;
  const int16_t barX = (DISP_W - barW) / 2;
  const int16_t barY = 19;
  strip.drawRoundRect(barX, barY, barW, barH, 3, F1_BORDER);
  int16_t fillW = (int16_t)(((barW - 2) * constrain((int)pctSnap, 0, 100)) / 100);
  if (fillW > 0)
  {
    strip.fillRoundRect(barX + 1, barY + 1, fillW, barH - 2, 2, F1_DANGER);
  }

  strip.pushSprite(0, stripY, 0, 0, DISP_W, stripH);
  strip.deleteSprite();
}


void drawF1SplashScreen()
{
  gF1MainScreenDrawn = false;

  fillCarbonFiberScreen(0, DISP_H);
  const bool big = (DISP_W >= 600);
  const int16_t cardW = big ? 480 : 252, cardH = big ? 220 : 124;
  const int16_t cardX = (DISP_W - cardW) / 2, cardY = (DISP_H - cardH) / 2;
  TFT_eSprite strip(&tft);
  strip.setColorDepth(16);
  if (strip.createSprite(DISP_W, 24) != nullptr)
  {
    for (int16_t y = cardY; y < (cardY + cardH); y += 24)
    {
      int16_t h = min((int16_t)24, (int16_t)((cardY + cardH) - y));
      fillCarbonFiberSlice(strip, y, h);
      for (int16_t py = 0; py < h; py++)
      {
        int16_t sy = y + py;
        if (sy <= cardY || sy >= (cardY + cardH - 1))
          continue;
        for (int16_t px = cardX + 1; px < (cardX + cardW - 1); px++)
        {
          strip.drawPixel(px, py, tft.alphaBlend(145, TFT_BLACK, strip.readPixel(px, py)));
        }
      }
      strip.pushSprite(0, y, 0, 0, DISP_W, h);
    }
    strip.deleteSprite();
  }

  tft.drawRoundRect(cardX, cardY, cardW, cardH, 10, F1_DANGER);

  int16_t bx = (DISP_W / 2) - 24;
  int16_t by = cardY + 18;
  tft.fillRoundRect(bx, by, 48, 28, 5, 0xD800);
  tft.fillTriangle(bx + 6,  by + 22, bx + 12, by + 6,  bx + 11, by + 22, TFT_WHITE);
  tft.fillTriangle(bx + 12, by + 6,  bx + 15, by + 6,  bx + 11, by + 22, TFT_WHITE);
  tft.fillTriangle(bx + 12, by + 6,  bx + 32, by + 6,  bx + 29, by + 10, TFT_WHITE);
  tft.fillTriangle(bx + 12, by + 6,  bx + 29, by + 10, bx + 11, by + 10, TFT_WHITE);
  tft.fillTriangle(bx + 13, by + 22, bx + 16, by + 14, bx + 16, by + 22, TFT_WHITE);
  tft.fillTriangle(bx + 16, by + 14, bx + 29, by + 14, bx + 26, by + 17, TFT_WHITE);
  tft.fillTriangle(bx + 16, by + 14, bx + 26, by + 17, bx + 15, by + 17, TFT_WHITE);
  tft.fillTriangle(bx + 31, by + 22, bx + 36, by + 6,  bx + 41, by + 6,  TFT_WHITE);
  tft.fillTriangle(bx + 31, by + 22, bx + 41, by + 6,  bx + 36, by + 22, TFT_WHITE);

  tft.setFreeFont(nullptr);
  tft.setTextFont(2);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);

  tft.setTextColor(TFT_WHITE);
  tft.drawString("FORMULA 1", DISP_W / 2, cardY + (big ? 92 : 60), big ? 4 : 2);

  tft.setTextColor(TFT_GOLD);
  tft.drawString("WORLD CHAMPIONSHIP", DISP_W / 2, cardY + (big ? 124 : 78), 2);

  tft.setTextDatum(TL_DATUM);
  updateF1SplashProgress();
}



extern bool gSoundEnabled;

struct F1NoteStep
{
  uint16_t freqHz;   // 0 = silence / gap
  uint16_t durMs;    // duration in ms
};

enum F1AudioSeqType
{
  F1_SEQ_NONE = 0,
  F1_SEQ_LIGHTS,
  F1_SEQ_THEME
};

// Locked-in 5 red gantry lights (1.0s apart: 140ms @ 587Hz + 860ms gap) -> 300ms @ 1175Hz release
static const F1NoteStep kF1LightsSeq[] = {
  {587, 140}, {0, 860},
  {587, 140}, {0, 860},
  {587, 140}, {0, 860},
  {587, 140}, {0, 860},
  {587, 140}, {0, 860},
  {1175, 300}
};
static const int kF1LightsLen = sizeof(kF1LightsSeq) / sizeof(kF1LightsSeq[0]);

// Verified Phrases 1-4 + Top D5 held (with crisp 25ms articulation gaps between notes)
static const F1NoteStep kF1ThemeSeq[] = {
  // Phrase 1: D4(900), E4(150), F4(150), D4(600), C4(600), C4(600), A3(600), B3(1200)
  {294, 875}, {0, 25}, {330, 135}, {0, 15}, {349, 135}, {0, 15},
  {294, 575}, {0, 25}, {262, 575}, {0, 25}, {262, 575}, {0, 25},
  {220, 575}, {0, 25}, {247, 1150}, {0, 50},

  // Phrase 2: D4(900), E4(150), F4(150), D4(600), C4(600), C4(600), F4(600), G4(1200)
  {294, 875}, {0, 25}, {330, 135}, {0, 15}, {349, 135}, {0, 15},
  {294, 575}, {0, 25}, {262, 575}, {0, 25}, {262, 575}, {0, 25},
  {349, 575}, {0, 25}, {392, 1150}, {0, 50},

  // Phrase 3: G4(900), A4(150), Bb4(150), G4(600), F4(600), F4(600), D4(600), E4(1200)
  {392, 875}, {0, 25}, {440, 135}, {0, 15}, {466, 135}, {0, 15},
  {392, 575}, {0, 25}, {349, 575}, {0, 25}, {349, 575}, {0, 25},
  {294, 575}, {0, 25}, {330, 1150}, {0, 50},

  // Phrase 4: G4(900), A4(150), Bb4(150), G4(600), F4(600), F4(600), Bb4(600), C5(1200)
  {392, 875}, {0, 25}, {440, 135}, {0, 15}, {466, 135}, {0, 15},
  {392, 575}, {0, 25}, {349, 575}, {0, 25}, {349, 575}, {0, 25},
  {466, 575}, {0, 25}, {523, 1150}, {0, 50},

  // Phrase 5 start: Top D5 held for 4 beats (2400ms)
  {587, 2400}
};
static const int kF1ThemeLen = sizeof(kF1ThemeSeq) / sizeof(kF1ThemeSeq[0]);

static F1AudioSeqType gF1SeqType = F1_SEQ_NONE;
static int gF1SeqIndex = 0;
static unsigned long gF1StepEndMs = 0;

static void startF1AudioSequence(F1AudioSeqType type)
{
  if (!gSoundEnabled)
    return;

  const F1NoteStep *seq = (type == F1_SEQ_LIGHTS) ? kF1LightsSeq : kF1ThemeSeq;
  gF1SeqType = type;
  gF1SeqIndex = 0;

#ifndef BOARD_WAVESHARE_43C
  if (seq[0].freqHz > 0)
    tone(AZTOUCH_BEEPER, seq[0].freqHz);
  else
    noTone(AZTOUCH_BEEPER);
#else
  (void)seq;
#endif

  gF1StepEndMs = millis() + seq[0].durMs;
}

void playF1StartingLightsSequence()
{
  startF1AudioSequence(F1_SEQ_LIGHTS);
}


void stopF1Audio()
{
  if (gF1SeqType != F1_SEQ_NONE)
  {
    gF1SeqType = F1_SEQ_NONE;
    gF1SeqIndex = 0;
#ifndef BOARD_WAVESHARE_43C
    noTone(AZTOUCH_BEEPER);
#endif
  }
}

void updateF1Audio()
{
  if (gF1SeqType == F1_SEQ_NONE)
    return;

  if (!gSoundEnabled)
  {
    stopF1Audio();
    return;
  }

  unsigned long now = millis();
  if ((long)(now - gF1StepEndMs) < 0)
    return;

  const F1NoteStep *seq = (gF1SeqType == F1_SEQ_LIGHTS) ? kF1LightsSeq : kF1ThemeSeq;
  int len = (gF1SeqType == F1_SEQ_LIGHTS) ? kF1LightsLen : kF1ThemeLen;

  gF1SeqIndex++;
  if (gF1SeqIndex >= len)
  {
    stopF1Audio();
    return;
  }

#ifndef BOARD_WAVESHARE_43C
  if (seq[gF1SeqIndex].freqHz > 0)
    tone(AZTOUCH_BEEPER, seq[gF1SeqIndex].freqHz);
  else
    noTone(AZTOUCH_BEEPER);
#endif

  gF1StepEndMs = now + seq[gF1SeqIndex].durMs;
}
