#include "nvs_config.h"
int gTargetYear = 2027, gTargetMonth = 6, gTargetDay = 15, gTargetHour = 10, gTargetMinute = 5;
#include <Preferences.h>
#include <WiFi.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <nvs.h>
#include <vector>

extern TFT_eSPI tft;
extern Preferences prefs;
extern char gHour[3];
extern char gMins[3];
extern char gDay[3];
extern char gMonth[3];
extern char gYear[5];
extern char gWhere[21];
extern char gHomeWhere[21];
extern bool gSoundEnabled;
extern bool gWeatherEnabled;
extern bool gDimmerEnabled;
extern bool gIslandPlusOne;
extern bool gRainAsPercent;
extern bool gF1ModeEnabled;
extern char gBgSetting[48];
extern char gClockHex[8];
extern uint16_t gClockColor565;
extern bool gClockColorIsBright;
extern time_t rawhol;
extern bool holidayCelebrated;
extern bool hasCachedCoords;
extern bool hasHomeCoords;
extern bool weatherGeoFailed;
extern bool homeGeoFailed;
extern bool hasDestUtcOffset;
extern String weatherTempStr;
extern String weatherCondStr;
extern unsigned long lastWeatherFetchMs;
extern volatile bool gSettingsUpdatedRedraw;
extern int16_t gTouchMinX, gTouchMaxX, gTouchMinY, gTouchMaxY;
extern bool gHasCornerCal;
extern int16_t gCalTLX, gCalTLY, gCalTRX, gCalTRY, gCalBRX, gCalBRY, gCalBLX, gCalBLY;
extern bool loadCustomBgFromFlash();
extern void startBackgroundWeatherFetch();

// Parses a hex RGB string (#RRGGBB) into RGB565 and updates brightness flag
void setClockColorFromHex(const String &hexIn)
{
  String h = hexIn;
  h.trim();
  if (!h.startsWith("#") || h.length() != 7)
    h = "#ffffff";
  strlcpy(gClockHex, h.c_str(), sizeof(gClockHex));

  uint32_t rgb = (uint32_t)strtoul(h.c_str() + 1, nullptr, 16);
  uint8_t r = (rgb >> 16) & 0xFF;
  uint8_t g = (rgb >> 8) & 0xFF;
  uint8_t b = rgb & 0xFF;

  gClockColor565 = tft.color565(r, g, b);
  int brightness = ((int)r * 299 + (int)g * 587 + (int)b * 114) / 1000;
  gClockColorIsBright = (brightness > 140);
}

// Validates date and time bounds
bool isValidDateTime(int hour, int mins, int day, int month, int year)
{
  if (hour < 0 || hour > 23) return false;
  if (mins < 0 || mins > 59) return false;
  if (month < 1 || month > 12) return false;
  if (day < 1 || day > 31) return false;
  if (year < 2024 || year > 2100) return false;
  return true;
}

// Loads all holiday, location, display, and touch calibration settings from NVS
void readPreferences()
{
  prefs.begin("holiday", false);
  String hour = prefs.getString("hour", "");
  String mins = prefs.getString("minute", "");
  String day = prefs.getString("day", "");
  String month = prefs.getString("month", "");
  String year = prefs.getString("year", "");
  String where = prefs.getString("destination", "");
  gIslandPlusOne = prefs.getBool("island_plus_one", false);

  auto readDatePart = [&](const char *k, int defVal, int minVal, int maxVal) -> int {
    int v = -9999;
    if (prefs.getType(k) == PT_STR) {
      String s = prefs.getString(k, "");
      if (s.length() > 0) v = s.toInt();
    } else if (prefs.isKey(k)) {
      v = prefs.getInt(k, -9999);
    }
    return (v >= minVal && v <= maxVal) ? v : defVal;
  };
  gTargetYear   = readDatePart("year",   gTargetYear,   2024, 2100);
  gTargetMonth  = readDatePart("month",  gTargetMonth,  1,    12);
  gTargetDay    = readDatePart("day",    gTargetDay,    1,    31);
  gTargetHour   = readDatePart("hour",   gTargetHour,   0,    23);
  gTargetMinute = readDatePart("minute", gTargetMinute, 0,    59);
  bool legacyF1 = prefs.getBool("f1_mode", false); if (prefs.isKey("f1_mode")) prefs.remove("f1_mode");
  auto readIntOrStr = [&](const char *k, int defVal) -> int {
    if (!prefs.isKey(k)) return defVal;
    if (prefs.getType(k) == PT_STR) {
      String s = prefs.getString(k, "");
      return (s.length() > 0) ? s.toInt() : defVal;
    }
    return prefs.getInt(k, defVal);
  };
  gHasReturnDate = prefs.getBool("has_ret", false);
  gRetYear = readIntOrStr("ret_year", 2026);
  gRetMonth = readIntOrStr("ret_month", 12);
  gRetDay = readIntOrStr("ret_day", 21);
  gRetHour = readIntOrStr("ret_hour", 23);
  gRetMinute = readIntOrStr("ret_minute", 0);  where.trim();
  bool hasAnyDate = prefs.isKey("year") || prefs.isKey("day") || prefs.isKey("month");
  if (!hasAnyDate)
  {
    if (where.length() == 0) where = "Horubadhoo";
    prefs.putString("destination", where);
    prefs.putInt("year", gTargetYear);
    prefs.putInt("month", gTargetMonth);
    prefs.putInt("day", gTargetDay);
    prefs.putInt("hour", gTargetHour);
    prefs.putInt("minute", gTargetMinute);
    prefs.putBool("island_plus_one", gIslandPlusOne);
  }
  hour = String(gTargetHour); mins = String(gTargetMinute); day = String(gTargetDay); month = String(gTargetMonth); year = String(gTargetYear);
  prefs.end();

  prefs.begin("location", false);
  String homeWhere = prefs.getString("home_city", "");
  homeWhere.trim();
  if (homeWhere.length() == 0)
  {
    homeWhere = "Croydon";
    prefs.putString("home_city", homeWhere);
  }
  prefs.end();

  prefs.begin("display", false);
  if (!prefs.isKey("auto_dim")) prefs.putBool("auto_dim", true);
  if (!prefs.isKey("weather_enabled")) prefs.putBool("weather_enabled", true);
  if (!prefs.isKey("rain_as_percent")) prefs.putBool("rain_as_percent", false);
  if (!prefs.isKey("sound_enabled")) prefs.putBool("sound_enabled", true);
  if (!prefs.isKey("formula1_mode")) prefs.putBool("formula1_mode", legacyF1);
  if (!prefs.isKey("bg_file")) prefs.putString("bg_file", "builtin");
  if (!prefs.isKey("clk_col")) prefs.putString("clk_col", "#ffffff");

  gDimmerEnabled = prefs.getBool("auto_dim", true);
  gWeatherEnabled = prefs.getBool("weather_enabled", true);
  gRainAsPercent = prefs.getBool("rain_as_percent", false);
  gSoundEnabled = prefs.getBool("sound_enabled", true);
#ifdef BOARD_WAVESHARE_43C
  extern uint8_t gMasterVolumePct;
  gMasterVolumePct = prefs.getUChar("master_vol", gSoundEnabled ? 80 : 0);
#endif
  gF1ModeEnabled = prefs.getBool("formula1_mode", false);
  strlcpy(gBgSetting, prefs.getString("bg_file", "builtin").c_str(), sizeof(gBgSetting));
  setClockColorFromHex(prefs.getString("clk_col", "#ffffff"));
  prefs.end();

  loadCustomBgFromFlash();

  prefs.begin("touch", false);
  const char *legacyTouchKeys[] = {"ccal", "tlx", "tly", "trx", "try", "brx", "bry", "blx", "bly"};
  for (const char *lk : legacyTouchKeys) {
    if (prefs.isKey(lk)) prefs.remove(lk);
  }
  gTouchMinX = (int16_t)prefs.getInt("min_x", 370);
  gTouchMaxX = (int16_t)prefs.getInt("max_x", 3700);
  gTouchMinY = (int16_t)prefs.getInt("min_y", 3600);
  gTouchMaxY = (int16_t)prefs.getInt("max_y", 470);
  gHasCornerCal = prefs.isKey("tl_x") && prefs.isKey("br_x");
  if (gHasCornerCal)
  {
    gCalTLX = (int16_t)prefs.getInt("tl_x", gTouchMaxX);
    gCalTLY = (int16_t)prefs.getInt("tl_y", gTouchMinY);
    gCalTRX = (int16_t)prefs.getInt("tr_x", gTouchMinX);
    gCalTRY = (int16_t)prefs.getInt("tr_y", gTouchMinY);
    gCalBRX = (int16_t)prefs.getInt("br_x", gTouchMinX);
    gCalBRY = (int16_t)prefs.getInt("br_y", gTouchMaxY);
    gCalBLX = (int16_t)prefs.getInt("bl_x", gTouchMaxX);
    gCalBLY = (int16_t)prefs.getInt("bl_y", gTouchMaxY);
  }
  prefs.end();

  int h = hour.toInt(), m = mins.toInt(), d = day.toInt(), mo = month.toInt(), y = year.toInt();
  if (!isValidDateTime(h, m, d, mo, y)) { h = 10; m = 0; d = 15; mo = 6; y = 2027; }
  snprintf(gHour, sizeof(gHour), "%02d", h);
  snprintf(gMins, sizeof(gMins), "%02d", m);
  snprintf(gDay, sizeof(gDay), "%02d", d);
  snprintf(gMonth, sizeof(gMonth), "%02d", mo);
  snprintf(gYear, sizeof(gYear), "%04d", y);
  strlcpy(gWhere, where.length() > 0 ? where.c_str() : "Holiday", sizeof(gWhere));
  strlcpy(gHomeWhere, homeWhere.c_str(), sizeof(gHomeWhere));

  if (prefs.begin("geocode", true))
  {
    if (prefs.isKey("home_utc_off"))
    {
      gHomeUtcOffsetSec = prefs.getLong("home_utc_off", 0L);
      hasHomeUtcOffset = true;
    }
    prefs.end();
  }
}

// Saves updated holiday date, time, and destination to NVS and updates runtime state
void writePreferences(String hour, String mins, String day, String month, String year, String where)
{
  hour.trim(); mins.trim(); day.trim(); month.trim(); year.trim(); where.trim();
  int h = hour.toInt(), m = mins.toInt(), d = day.toInt(), mo = month.toInt(), y = year.toInt();
  if (!isValidDateTime(h, m, d, mo, y)) return;

  String destClean = (where.length() > 0) ? where : String("Holiday");
  bool destChanged = !destClean.equalsIgnoreCase(String(gWhere));
  if (!prefs.begin("holiday", false)) return;

  gTargetYear = y; gTargetMonth = mo; gTargetDay = d; gTargetHour = h; gTargetMinute = m;
  bool tzChanged = (prefs.getBool("island_plus_one", false) != gIslandPlusOne);
  const char *legacyDateKeys[] = {"year", "month", "day", "hour", "minute"};
  for (const char *dk : legacyDateKeys) {
    if (prefs.getType(dk) == PT_STR) prefs.remove(dk);
  }
  prefs.putString("destination", destClean);
  prefs.putInt("year", gTargetYear);
  prefs.putInt("month", gTargetMonth);
  prefs.putInt("day", gTargetDay);
  prefs.putInt("hour", gTargetHour);
  prefs.putInt("minute", gTargetMinute);
  prefs.putBool("island_plus_one", gIslandPlusOne);
  prefs.putBool("has_ret", gHasReturnDate);
  prefs.putInt("ret_year", gRetYear);
  prefs.putInt("ret_month", gRetMonth);
  prefs.putInt("ret_day", gRetDay);
  prefs.putInt("ret_hour", gRetHour);
  prefs.putInt("ret_minute", gRetMinute);
  prefs.end();

  snprintf(gHour, sizeof(gHour), "%02d", h);
  snprintf(gMins, sizeof(gMins), "%02d", m);
  snprintf(gDay, sizeof(gDay), "%02d", d);
  snprintf(gMonth, sizeof(gMonth), "%02d", mo);
  snprintf(gYear, sizeof(gYear), "%04d", y);
  strlcpy(gWhere, destClean.c_str(), sizeof(gWhere));

  struct tm holtm = {};
  holtm.tm_hour = h; holtm.tm_min = m; holtm.tm_mday = d;
  holtm.tm_mon = mo - 1; holtm.tm_year = y - 1900; holtm.tm_isdst = -1;
  time_t newRawHol = mktime(&holtm);
  if (newRawHol != (time_t)-1) rawhol = newRawHol;
  holidayCelebrated = false;

  if (destChanged || tzChanged)
  {
    if (prefs.begin("geocode", false)) { prefs.remove("dest_name"); prefs.remove("dest_latitude"); prefs.remove("dest_longitude"); prefs.end(); }
    hasCachedCoords = false; hasHomeCoords = false;
    weatherGeoFailed = false; homeGeoFailed = false; hasDestUtcOffset = false;
    weatherTempStr = ""; weatherCondStr = "";
    lastWeatherFetchMs = millis();
    startBackgroundWeatherFetch();
  }
  gSettingsUpdatedRedraw = true;
}

// Saves a Wi-Fi credential pair into the 5-slot MRU NVS list
void saveWifiSlot(const String &ssid, const String &pass)
{
  if (ssid.length() == 0) return;
  String ssids[5], passes[5];
  int count = 0;
  prefs.begin("wifi_networks", false);
  for (int i = 0; i < 5; i++)
  {
    String s = prefs.getString(("ssid_" + String(i)).c_str(), "");
    String p = prefs.getString(("password_" + String(i)).c_str(), "");
    if (s.length() > 0 && s != ssid && count < 4) { ssids[count] = s; passes[count] = p; count++; }
  }
  prefs.putString("ssid_0", ssid);
  prefs.putString("password_0", pass);
  for (int i = 0; i < count; i++)
  {
    prefs.putString(("ssid_" + String(i + 1)).c_str(), ssids[i]);
    prefs.putString(("password_" + String(i + 1)).c_str(), passes[i]);
  }
  for (int i = count + 1; i < 5; i++)
  {
    prefs.remove(("ssid_" + String(i)).c_str());
    prefs.remove(("password_" + String(i)).c_str());
  }
  prefs.end();
}

// Loads up to 5 saved Wi-Fi networks into WiFiMulti and formats a display label
int loadSavedWifiSlots(WiFiMulti &wmMulti, String &summaryLabel)
{
  int count = 0;
  String firstSsid = "";
  prefs.begin("wifi_networks", true);
  for (int i = 0; i < 5; i++)
  {
    String s = prefs.getString(("ssid_" + String(i)).c_str(), "");
    String p = prefs.getString(("password_" + String(i)).c_str(), "");
    if (s.length() > 0)
    {
      wmMulti.addAP(s.c_str(), (p.length() > 0) ? p.c_str() : nullptr);
      if (count == 0) firstSsid = s;
      count++;
    }
  }
  prefs.end();
  summaryLabel = (count == 0) ? "" : ((count == 1) ? firstSsid : (String(count) + " saved networks"));
  return count;
}

// Clears a single user NVS namespace
void clearUserNvsNamespace(const String &ns)
{
  if (prefs.begin(ns.c_str(), false)) { prefs.clear(); prefs.end(); }
  if (ns == "wifi_networks") WiFi.disconnect(true, true);
}

// Clears all user NVS namespaces and disconnects Wi-Fi
void clearAllUserNvs()
{
  const char *namespaces[] = {"holiday", "location", "display", "touch", "geocode", "wifi_networks"};
  for (const char *ns : namespaces)
  {
    if (prefs.begin(ns, false)) { prefs.clear(); prefs.end(); }
  }
  WiFi.disconnect(true, true);
}

// Removes any legacy NVS namespaces not in the active whitelist
void purgeLegacyNvsNamespaces()
{
  auto isProtected = [](const String &ns) -> bool {
    return (ns == "holiday" || ns == "location" || ns == "display" || ns == "touch" ||
            ns == "geocode" || ns == "wifi_networks" || ns == "nvs.net80211" ||
            ns == "phy" || ns == "dhcp_state");
  };
  std::vector<String> legacy;
  nvs_iterator_t it = nvs_entry_find("nvs", nullptr, NVS_TYPE_ANY);
  while (it != nullptr)
  {
    nvs_entry_info_t info;
    nvs_entry_info(it, &info);
    String ns = String(info.namespace_name);
    if (!isProtected(ns)) legacy.push_back(ns);
    it = nvs_entry_next(it);
  }
  for (const String &ns : legacy)
  {
    if (prefs.begin(ns.c_str(), false)) { prefs.clear(); prefs.end(); }
  }
}

extern char gWhere[21];
extern bool gIslandPlusOne;
long gHomeUtcOffsetSec = 0;
bool hasHomeUtcOffset = false;
int gRetYear = 0, gRetMonth = 0, gRetDay = 0, gRetHour = 0, gRetMinute = 0;
bool gHasReturnDate = false;

static time_t makeUtcFromParts(int y, int mo, int d, int h, int mi) {
  if (y < 2020 || mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
  int yr = y - (mo <= 2 ? 1 : 0);
  int era = (yr >= 0 ? yr : yr - 399) / 400;
  unsigned yoe = (unsigned)(yr - era * 400);
  unsigned doy = (153 * (mo + (mo > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + (long)doe - 719468L;
  return (time_t)(days * 86400L + h * 3600L + mi * 60L);
}

time_t getDepartureUtcEpoch() {
  time_t localDep = makeUtcFromParts(gTargetYear, gTargetMonth, gTargetDay, gTargetHour, gTargetMinute);
  if (localDep <= 0) return 0;
  return localDep - (hasHomeUtcOffset ? gHomeUtcOffsetSec : 0L);
}

time_t getReturnUtcEpoch() {
  if (!gHasReturnDate) return 0;
  time_t localRet = makeUtcFromParts(gRetYear, gRetMonth, gRetDay, gRetHour, gRetMinute);
  if (localRet <= 0) return 0;
  extern long getEffectiveDestOffsetSec();
  extern bool hasDestUtcOffset;
  long destOff = hasDestUtcOffset ? getEffectiveDestOffsetSec() : ((hasHomeUtcOffset ? gHomeUtcOffsetSec : 0L) + (gIslandPlusOne ? 3600L : 0L));
  return localRet - destOff;
}

HolidayState getHolidayState(time_t nowUtc) {
  if (strlen(gWhere) == 0) return HOLIDAY_ENDED;
  time_t depUtc = getDepartureUtcEpoch();
  if (depUtc <= 0) return HOLIDAY_ENDED;
  if (nowUtc < depUtc) return HOLIDAY_COUNTDOWN;
  if (!gHasReturnDate) return HOLIDAY_ACTIVE;
  time_t retUtc = getReturnUtcEpoch();
  if (retUtc > depUtc && nowUtc < retUtc) return HOLIDAY_ACTIVE;
  return HOLIDAY_ENDED;
}

long getActiveLocalOffsetSec(time_t nowUtc) {
  if (getHolidayState(nowUtc) == HOLIDAY_ACTIVE) {
    extern long getEffectiveDestOffsetSec();
    extern bool hasDestUtcOffset;
    return hasDestUtcOffset ? getEffectiveDestOffsetSec() : (18000L + (gIslandPlusOne ? 3600L : 0L));
  }
  return hasHomeUtcOffset ? gHomeUtcOffsetSec : 0L;
}

time_t getHomeLocalEpoch(time_t nowUtc) { return nowUtc + (hasHomeUtcOffset ? gHomeUtcOffsetSec : 0L); }
time_t getDestLocalEpoch(time_t nowUtc) {
  extern long getEffectiveDestOffsetSec();
  extern bool hasDestUtcOffset;
  long off = hasDestUtcOffset ? getEffectiveDestOffsetSec() : ((hasHomeUtcOffset ? gHomeUtcOffsetSec : 0L) + (gIslandPlusOne ? 3600L : 0L));
  return nowUtc + off;
}
time_t getActiveLocalEpoch(time_t nowUtc) { return nowUtc + getActiveLocalOffsetSec(nowUtc); }

void saveReturnDateSettings() {
  Preferences p;
  p.begin("holiday", false);
  p.putInt("ret_year", gRetYear);
  p.putInt("ret_month", gRetMonth);
  p.putInt("ret_day", gRetDay);
  p.putInt("ret_hour", gRetHour);
  p.putInt("ret_minute", gRetMinute);
  p.putBool("has_ret", gHasReturnDate);
  p.end();
}


