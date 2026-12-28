#pragma once
#include <Arduino.h>

extern char otaHostname[24];
extern char gBgSetting[48];
extern bool gMdnsOk;

// Computes unique mDNS/AP hostname from ESP32 eFuse MAC
void initHostname();

// Verifies /bg.jpg in LittleFS
bool loadCustomBgFromFlash();

// Downloads a preset JPEG from GitHub into LittleFS /bg.jpg
bool downloadPresetBgToFlash(const String &fileName);

// Frees any temporary background JPEG buffer
void freeCustomBgBuffer();

// Registers all HTTP endpoints and starts the port 80 WebServer
bool setupOTA();
