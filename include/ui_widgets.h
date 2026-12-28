#pragma once
#include <Arduino.h>
#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
#else
#include <TFT_eSPI.h>
#endif

// Unified Dark-Slate UI Palette
constexpr uint16_t UI_BG         = 0x0000;
constexpr uint16_t UI_CARD       = 0x18E3;
constexpr uint16_t UI_CARD_ALT   = 0x10A2;
constexpr uint16_t UI_BORDER     = 0x39E7;
constexpr uint16_t UI_ACCENT     = 0x067F;
constexpr uint16_t UI_ACCENT_DK  = 0x02B0;
constexpr uint16_t UI_SUCCESS    = 0x07E8;
constexpr uint16_t UI_SUCCESS_DK = 0x0386;
constexpr uint16_t UI_DANGER     = 0xF986;
constexpr uint16_t UI_DANGER_DK  = 0x6000;
constexpr uint16_t UI_TEXT_MUTED = 0x9CD3;

// Displays a full-screen or top-bar error message
void showScreenError(const char *title, const char *detail, bool fullScreen = true, unsigned long pauseMs = 3000);

// Draws the unified top header bar with cyan accent pill and optional right badge
void drawModernHeader(const char *title, const char *badgeText = nullptr);

// Draws a rounded modern UI button with centered label
void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                      const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol = TFT_WHITE);

// Renders a scannable QR code inside a white quiet-zone card
void drawQrCodeCard(int16_t cardX, int16_t cardY, int16_t cardSize, const String &payload);

// Draws a live telemetry sparkline history card
void drawMiniSparkCard(int16_t x, int16_t y, int16_t w, int16_t h,
                       const char *title, const String &valStr, uint16_t lineCol,
                       const uint8_t *hist, int count, int headIdx, int capacity);

// Opens the interactive 4-card live telemetry System Monitor screen
void showSystemMonitorScreen();
