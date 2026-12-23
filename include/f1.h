#pragma once

#include <Arduino.h>

struct F1SessionInfo
{
  char shortName[8];   // "FP1", "FP2", "FP3", "SQ", "SPRINT", "QUALI", "RACE"
  char fullName[16];   // "Practice 1", "Sprint Quali", "Qualifying", "Race", etc.
  time_t epochUtc;     // Exact UTC start timestamp
  bool valid;
};

struct F1DriverStanding
{
  int pos;
  char code[4];        // "VER", "NOR", "LEC", etc.
  char name[18];
  char teamId[16];
  int points;
  int wins;
  bool valid;
};

struct F1ConstructorStanding
{
  int pos;
  char name[18];
  char teamId[16];
  int points;
  int wins;
  bool valid;
};

struct F1RaceCalendarItem
{
  int season;
  int round;
  char raceName[32];
  char country[20];
  char locality[22];
  char circuit[28];
  char dateShort[10];
  time_t raceEpochUtc;
  F1SessionInfo sessions[5];
  int sessionCount;
  bool hasSprint;
  bool valid;
};

struct F1RaceResultItem
{
  int pos;
  char posText[4];     // "1", "2", "R", "D", etc.
  char code[4];        // "VER", "NOR", "LEC"
  char name[18];       // Driver surname
  char teamId[16];
  char gapOrStatus[14]; // "1:31:05.1", "+4.213s", "+1 Lap", "DNF"
  int points;
  bool valid;
};

extern bool gF1ModeEnabled;
extern volatile bool f1FetchInProgress;
extern volatile bool f1ReadyToDraw;
extern volatile bool gF1MainScreenDrawn;

void openF1HubScreen();
void startBackgroundF1Fetch(bool fetchStandingsAndCal = false);
bool getNextF1Session(F1SessionInfo &outSession, String &outGpTitle, String &outLocality, int &outRound, int &outSeason);
void drawF1MainStatic();
void drawF1RoundPanel();
void drawF1MainCountdown(int days, int hours, int mins, int secs, bool showColon, time_t rawLocal);
void drawF1WeekendStrip(int16_t stripY, int16_t stripH, time_t nowUtc);
bool hasF1ScheduleLoaded();
void drawF1SplashScreen();
void updateF1SplashProgress();
void playF1StartingLightsSequence();
void playF1ThemeMelody();
void stopF1Audio();
void updateF1Audio();
