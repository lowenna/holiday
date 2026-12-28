#pragma once
#include <Arduino.h>
#include <WiFiManager.h>

enum BootStepState
{
  BOOT_STEP_PENDING,
  BOOT_STEP_ACTIVE,
  BOOT_STEP_WARN,
  BOOT_STEP_DONE
};

extern uint8_t gCpu0LoadPct;
extern uint8_t gCpu1LoadPct;
extern uint32_t gLoopCount;
extern uint32_t gLoopHz;
extern uint32_t gMaxLoopMs;
extern uint32_t gTotalTaps;

void initCpuTelemetry();
void updateTelemetry();
void updateCpuAndLoopStats(uint32_t localLoops, uint32_t localPeakMs);

void updateBootStepRow(int rowIndex, BootStepState state, const String &line1, const String &line2 = "");
void drawBootWelcomeScreen(const String &savedSsid);
void drawSetupPortalScreen(const String &apName, bool isFirstBoot);
bool runNonBlockingPortal(WiFiManager &wm, unsigned long timeoutMs, bool *outCancelled);
void configModeCallback(WiFiManager *myWiFiManager);
void openWifiSetupDirect(bool isArrived);
bool syncTimeFromHttpHeader();

