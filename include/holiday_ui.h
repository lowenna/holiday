#pragma once
#include <Arduino.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif
#include <WebServer.h>
#include <time.h>

extern int countdownClockMode;
extern bool isClockModePillVisible;
extern unsigned long clockModePillShownMs;
constexpr unsigned long CLOCK_MODE_PILL_MS = 2500UL;

// Sprite and background rendering helpers
void initSprites();
void drawStaticBackgroundImage();
void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH);
void sendBuiltinBgJpg(WebServer &srv);
void drawWifiSignalBars(int x, int y);
void drawSettingsGearIcon(TFT_eSprite &spr, int cx, int cy, uint16_t col);

// Main Holiday Countdown UI
void displayCurrentTimeSprite(time_t rawLocal);
void displaySSIDAndWhen();
void drawWhere(bool isArrived);
void drawCountdownLeft(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawLocal);
void hideClockModePill();
void showClockModePill(bool isArrived);
void cycleCountdownClockMode(bool isArrived);

// In-app Status & Settings screens
void openSystemTelemetryScreen();
void openWebPortalScreen();
void openInAppSetup();
#ifdef BOARD_WAVESHARE_43C
void drawWaveshareCockpitWidgets(bool isArrived, long diffSecs);
bool handleWaveshareDockTouch(uint16_t tx, uint16_t ty);
#endif
