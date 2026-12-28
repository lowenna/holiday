#pragma once
#include <Arduino.h>

extern bool otaInProgress;
extern String pendingCloudOtaUrl;

// Renders the firmware update progress bar screen
void drawOtaProgressScreen(const char *statusText, int percent);

// Handles multipart HTTP firmware binary upload (/update)
void handleOTAUpload();

// Checks GitHub version.json on boot and prompts user to install if newer
void checkAndPromptFirmwareUpdate();

// Triggers a cloud OTA download and flash from a web portal URL
void triggerCloudOTAFromWeb(const String &binUrl);

// Fetches raw version.json from GitHub for the web UI
String fetchRemoteVersionJson();
