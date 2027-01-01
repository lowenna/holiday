#pragma once
#ifdef BOARD_WAVESHARE_43C
#include <Arduino.h>

void loadMarketsConfig();
void saveMarketsConfig(const String &tickersCsv, bool showFx);
String getMarketsConfigJson();
void openMarketsScreen();
#endif