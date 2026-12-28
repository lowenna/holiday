#pragma once
#include <Arduino.h>

#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <XPT2046_Touchscreen.h>
extern XPT2046_Touchscreen touch;
#endif

#include <Arduino.h>

extern uint8_t currentBacklightLevel;
extern bool inDimClockMode;
extern unsigned long lastBacklightBoostMs;
extern int16_t gLastTouchX;
extern int16_t gLastTouchY;
extern int16_t gLastTouchZ;
extern volatile bool gVirtualTapPending;
extern volatile uint16_t gVirtualTapX;
extern volatile uint16_t gVirtualTapY;

// Initializes XPT2046 SPI touchscreen
void initTouchscreen();

// Reads a calibrated touch coordinate (supports virtual taps and 4-corner bilinear mapping)
bool getTouchPixel(uint16_t &x, uint16_t &y);

// Displays feedback banner when startup calibration is queued
void notifyStartupCalibrationQueued();

// Runs interactive 4-corner crosshair touch calibration and saves to NVS
void runTouchCalibration();

// Initializes 5 kHz active-LOW PWM backlight on GPIO 15
void initBacklightPWM();

// Restores full UI when waking from dim night clock mode
void wakeFromDimClockMode(bool isArrived);

// Manages automatic backlight fade and transition to dim clock mode
void updateAutoBacklight(bool isArrived);

#ifdef BOARD_WAVESHARE_43C
extern uint8_t gMasterVolumePct;
#endif
