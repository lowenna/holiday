#pragma once
#include <Arduino.h>
#include <WiFiMulti.h>

// Validates date and time bounds
bool isValidDateTime(int hour, int mins, int day, int month, int year);

// Loads all holiday, location, display, and touch calibration settings from NVS
void readPreferences();

// Saves updated holiday date, time, and destination to NVS and updates runtime state
void writePreferences(String hour, String mins, String day, String month, String year, String where);

// Saves a Wi-Fi credential pair into the 5-slot MRU NVS list
void saveWifiSlot(const String &ssid, const String &pass);

// Loads up to 5 saved Wi-Fi networks into WiFiMulti and formats a display label
int loadSavedWifiSlots(WiFiMulti &wmMulti, String &summaryLabel);

// Clears a single user NVS namespace
void clearUserNvsNamespace(const String &ns);

// Clears all user NVS namespaces and disconnects Wi-Fi
void clearAllUserNvs();

// Removes any legacy NVS namespaces not in the active whitelist
void purgeLegacyNvsNamespaces();

// Parses a hex RGB string (#RRGGBB) into RGB565 and updates brightness flag
void setClockColorFromHex(const String &hexIn);
