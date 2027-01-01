volatile bool gPortalTouchPending = false;
#include <stdint.h>
volatile int16_t gPortalTouchX = 0, gPortalTouchY = 0;
#include "touch_backlight.h"
#include "display_config.h"
#include "nvs_config.h"
#include <Arduino.h>
#include <Preferences.h>


#ifdef BOARD_WAVESHARE_43C
#include "waveshare_43c_hal.h"
extern LGFX_Waveshare43C tft;
#else
#include <SPI.h>
#include <TFT_eSPI.h>
constexpr int8_t AZTOUCH_TOUCH_CS  = 14;
constexpr int8_t AZTOUCH_TOUCH_IRQ = 27;
constexpr int8_t AZTOUCH_BL_PIN    = 15;
XPT2046_Touchscreen touch(AZTOUCH_TOUCH_CS, AZTOUCH_TOUCH_IRQ);
extern TFT_eSPI tft;
#endif

int16_t gTouchMinX = 260, gTouchMaxX = 3820;
int16_t gTouchMinY = 260, gTouchMaxY = 3820;
bool gHasCornerCal = false;
int16_t gCalTLX = 0, gCalTLY = 0, gCalTRX = 0, gCalTRY = 0;
int16_t gCalBRX = 0, gCalBRY = 0, gCalBLX = 0, gCalBLY = 0;
int16_t gLastTouchX = -1, gLastTouchY = -1, gLastTouchZ = -1;

volatile bool gVirtualTapPending = false;
volatile uint16_t gVirtualTapX = 0;
volatile uint16_t gVirtualTapY = 0; volatile int gVirtualSwipeSteps = 0; volatile int gVirtualSwipeTotal = 6; volatile int16_t gVsX1 = 0, gVsY1 = 0, gVsX2 = 0, gVsY2 = 0;

bool inDimClockMode = false;
uint8_t currentBacklightLevel = 255;
uint8_t gBacklightMode = 0;
#ifdef BOARD_WAVESHARE_43C
uint8_t gMasterVolumePct = 80;
#endif
unsigned long lastBacklightBoostMs = 0;

static constexpr uint8_t BL_BRIGHT_DAY   = 255;
static constexpr uint8_t BL_BRIGHT_EVNG  = 140;
static constexpr uint8_t BL_BRIGHT_NIGHT = 35;

/**
 * @brief Initializes the board-specific touchscreen controller (XPT2046 SPI or GT911 I2C).
 */
void initTouchscreen()
{
#ifdef BOARD_WAVESHARE_43C
  // GT911 is initialized inside tft.init() via LovyanGFX
#else
  pinMode(AZTOUCH_TOUCH_CS, OUTPUT);
  digitalWrite(AZTOUCH_TOUCH_CS, HIGH);
  SPI.begin(18, 19, 23, 5);
  touch.begin(SPI);
  touch.setRotation(1);
#endif
}

/**
 * @brief Draws a confirmation banner on the boot screen when touch calibration is queued.
 */
void notifyStartupCalibrationQueued()
{
  int16_t y = DISP_H - 42;
  tft.fillRoundRect(20, y, DISP_W - 40, 28, 8, 0x0386);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, 0x0386);
  tft.drawString("Touch calibration queued...", DISP_W / 2, y + 14, 2);
}

/**
 * @brief Reads a single touch event (or pending web /tap coordinate) in display pixels.
 */
bool getTouchPixel(uint16_t &px, uint16_t &py)
{
  if (gVirtualSwipeSteps > 0) { int idx = gVirtualSwipeTotal - gVirtualSwipeSteps; int denom = (gVirtualSwipeTotal > 1) ? (gVirtualSwipeTotal - 1) : 1; px = (uint16_t)constrain(gVsX1 + ((gVsX2 - gVsX1) * idx) / denom, 0, DISP_W - 1); py = (uint16_t)constrain(gVsY1 + ((gVsY2 - gVsY1) * idx) / denom, 0, DISP_H - 1); gVirtualSwipeSteps--; lastBacklightBoostMs = millis(); return true; } if (gVirtualTapPending) { px = gVirtualTapX; py = gVirtualTapY; gVirtualTapPending = false; lastBacklightBoostMs = millis(); return true; }

#ifdef BOARD_WAVESHARE_43C
  uint16_t tx = 0, ty = 0;
  if (tft.getTouch(&tx, &ty))
  {
    if (tx >= DISP_W) tx = DISP_W - 1;
    if (ty >= DISP_H) ty = DISP_H - 1;
    px = tx;
    py = ty;
    gLastTouchX = tx;
    gLastTouchY = ty;
    gLastTouchZ = 100;
    lastBacklightBoostMs = millis();
    return true;
  }
  return false;
#else
  if (!touch.touched()) return false;
  TS_Point p = touch.getPoint();
  if (p.z < 250) return false;
  gLastTouchX = p.x;
  gLastTouchY = p.y;
  gLastTouchZ = p.z;

  long mx = 0, my = 0;
  if (gHasCornerCal && abs(gCalTRX - gCalTLX) > 400 && abs(gCalBLY - gCalTLY) > 400)
  {
    float topX = (float)(p.x - gCalTLX) / (float)(gCalTRX - gCalTLX);
    float botX = (float)(p.x - gCalBLX) / (float)(gCalBRX - gCalBLX);
    float fx = 0.5f * (topX + botX);

    float leftY = (float)(p.y - gCalTLY) / (float)(gCalBLY - gCalTLY);
    float rightY = (float)(p.y - gCalTRY) / (float)(gCalBRY - gCalTRY);
    float fy = 0.5f * (leftY + rightY);

    mx = lroundf(20.0f + fx * (float)(320 - 40));
    my = lroundf(20.0f + fy * (float)(240 - 40));
  }
  else
  {
    mx = map(p.x, gTouchMinX, gTouchMaxX, 0, 320 - 1);
    my = map(p.y, gTouchMinY, gTouchMaxY, 0, 240 - 1);
  }
  if (mx < 0) mx = 0;
  if (mx >= 320) mx = 320 - 1;
  if (my < 0) my = 0;
  if (my >= 240) my = 240 - 1;
  px = (uint16_t)mx;
  py = (uint16_t)my;
  lastBacklightBoostMs = millis();
  return true;
#endif
}

/**
 * @brief Runs interactive 4-corner resistive touch calibration on AZ-Touch (no-op on GT911).
 */
void runTouchCalibration()
{
#ifdef BOARD_WAVESHARE_43C
  return;
#else
  const int16_t cx[4] = {20, 320 - 20, 320 - 20, 20};
  const int16_t cy[4] = {20, 20, 240 - 20, 240 - 20};
  int16_t rx[4] = {0}, ry[4] = {0};

  for (int i = 0; i < 4; i++)
  {
    tft.fillScreen(TFT_BLACK);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_CYAN, TFT_BLACK);
    tft.drawString("TOUCH CALIBRATION", 320 / 2, 240 / 2 - 14, 4);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    tft.drawString("Tap the yellow crosshair", 320 / 2, 240 / 2 + 16, 2);
    tft.drawCircle(cx[i], cy[i], 12, TFT_YELLOW);
    tft.drawLine(cx[i] - 16, cy[i], cx[i] + 16, cy[i], TFT_RED);
    tft.drawLine(cx[i], cy[i] - 16, cx[i], cy[i] + 16, TFT_RED);

    while (touch.touched()) delay(20);
    while (true)
    {
      if (touch.touched())
      {
        TS_Point p = touch.getPoint();
        if (p.z > 300)
        {
          rx[i] = p.x;
          ry[i] = p.y;
          break;
        }
      }
      delay(15);
    }
    while (touch.touched()) delay(20);
  }

  gCalTLX = rx[0]; gCalTLY = ry[0];
  gCalTRX = rx[1]; gCalTRY = ry[1];
  gCalBRX = rx[2]; gCalBRY = ry[2];
  gCalBLX = rx[3]; gCalBLY = ry[3];
  gHasCornerCal = true;
  Preferences p;
  if (p.begin("touch", false))
  {
    p.putInt("tl_x", gCalTLX);
    p.putInt("tl_y", gCalTLY);
    p.putInt("tr_x", gCalTRX);
    p.putInt("tr_y", gCalTRY);
    p.putInt("br_x", gCalBRX);
    p.putInt("br_y", gCalBRY);
    p.putInt("bl_x", gCalBLX);
    p.putInt("bl_y", gCalBLY);
    const char *legacyKeys[] = {"ccal", "tlx", "tly", "trx", "try", "brx", "bry", "blx", "bly"};
    for (const char *lk : legacyKeys) {
      if (p.isKey(lk)) p.remove(lk);
    }
    p.end();
  }

  tft.fillScreen(TFT_BLACK);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.drawString("Calibration Saved!", 320 / 2, 240 / 2, 4);
  delay(600);
#endif
}

/**
 * @brief Initializes PWM backlight control (AZ-Touch GPIO 15) or CH422G backlight enable (Waveshare 4.3C).
 */
void initBacklightPWM()
{
  currentBacklightLevel = 255;
#ifdef BOARD_WAVESHARE_43C
  ws43cSetBacklight(true);
#else
  ledcSetup(0, 5000, 8);
  ledcAttachPin(AZTOUCH_BL_PIN, 0);
  ledcWrite(0, 255);
#endif
}

/**
 * @brief Adjusts backlight brightness based on time of day, idle boost timer, or manual override.
 */
void updateAutoBacklight(bool hasValidTime)
{
  extern bool gDimmerEnabled;
  extern bool isWeatherPopupOpen;

  if (!inDimClockMode && gDimmerEnabled && gBacklightMode == 0 && !isWeatherPopupOpen &&
      hasValidTime && (millis() - lastBacklightBoostMs > 60000UL))
  {
    struct tm ti;
    if (getLocalTime(&ti, 5))
    {
      if (ti.tm_hour >= 23 || ti.tm_hour < 6)
      {
        inDimClockMode = true;
      }
    }
  }

  uint8_t target = BL_BRIGHT_DAY;
  if (inDimClockMode) target = BL_BRIGHT_NIGHT;
  else if (gBacklightMode == 1) target = BL_BRIGHT_DAY;
  else if (gBacklightMode == 2) target = BL_BRIGHT_NIGHT;
  else if (gBacklightMode == 3) target = 0;
  else if (gDimmerEnabled && hasValidTime && (millis() - lastBacklightBoostMs > 15000UL))
  {
    struct tm ti;
    if (getLocalTime(&ti, 5))
    {
      if (ti.tm_hour >= 23 || ti.tm_hour < 6) target = BL_BRIGHT_NIGHT;
      else if (ti.tm_hour >= 20) target = BL_BRIGHT_EVNG;
    }
  }

  if (abs((int)target - (int)currentBacklightLevel) >= 2)
  {
    currentBacklightLevel = target;
#ifdef BOARD_WAVESHARE_43C
    ws43cSetBacklight(inDimClockMode || currentBacklightLevel > 10);
#else
    ledcWrite(0, currentBacklightLevel);
#endif
  }
}

/**
 * @brief Exits dim clock mode and restores daytime backlight brightness.
 */
void wakeFromDimClockMode(bool redrawScreen)
{
  inDimClockMode = false;
  if (gBacklightMode == 3) gBacklightMode = 0;
  lastBacklightBoostMs = millis();
  currentBacklightLevel = BL_BRIGHT_DAY;
#ifdef BOARD_WAVESHARE_43C
  ws43cSetBacklight(true);
#else
  ledcWrite(0, BL_BRIGHT_DAY);
#endif
  (void)redrawScreen;
}

#ifdef BOARD_WAVESHARE_43C
static bool sWsTouchActive = false;
static uint16_t sWsStartX = 0, sWsStartY = 0;
static uint16_t sWsCurrX = 0, sWsCurrY = 0;
static uint16_t sWsPrevX = 0;
static unsigned long sWsPrevMs = 0;
static float sWsInstVelPxPerMs = 0.0f;
static bool sWsDraggingWeather = false;
static int8_t sWsSwipeDir = 0; // 1=Down, 2=Up, 3=Left, 4=Right

bool isWaveshareTouchActive()
{
  return sWsTouchActive;
}

int8_t consumeWaveshareSwipe()
{
  int8_t d = sWsSwipeDir;
  sWsSwipeDir = 0;
  return d;
}

void updateWaveshareGestures()
{
  extern bool gF1ModeEnabled;
  extern bool inDimClockMode;
  extern bool isWeatherPopupOpen;
  extern void scrollWeatherRibbonByPx(float deltaPx, bool snapToSlot);
  extern void releaseWeatherRibbonWithVelocity(float velPxPerMs);
  extern void stopWeatherRibbonInertia();

  uint16_t tx = 0, ty = 0;
  bool hasTouch = (gVirtualSwipeSteps > 0) ? getTouchPixel(tx, ty) : tft.getTouch(&tx, &ty);
  unsigned long nowMs = millis();

  if (hasTouch)
  {
    if (!sWsTouchActive)
    {
      sWsTouchActive = true;
      sWsStartX = tx;
      sWsStartY = ty;
      sWsCurrX = tx;
      sWsCurrY = ty;
      sWsPrevX = tx;
      sWsPrevMs = nowMs;
      sWsInstVelPxPerMs = 0.0f;
      sWsDraggingWeather = false;
      if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen && ty >= 152 && ty <= 292)
      {
        stopWeatherRibbonInertia();
      }
    }
    else
    {
      int16_t stepDx = (int16_t)tx - (int16_t)sWsCurrX;
      int16_t totalDx = (int16_t)tx - (int16_t)sWsStartX;
      int16_t totalDy = (int16_t)ty - (int16_t)sWsStartY;
      unsigned long dt = nowMs - sWsPrevMs;
      if (dt > 0)
      {
        float v = (float)(-(int16_t)(tx - sWsPrevX)) / (float)dt;
        sWsInstVelPxPerMs = (sWsInstVelPxPerMs * 0.45f) + (v * 0.55f);
        sWsPrevX = tx;
        sWsPrevMs = nowMs;
      }

      if (!gF1ModeEnabled && !inDimClockMode && !isWeatherPopupOpen && sWsStartY >= 152 && sWsStartY <= 292)
      {
        if (!sWsDraggingWeather && abs(totalDx) > 4 && abs(totalDx) > abs(totalDy))
        {
          sWsDraggingWeather = true;
        }
        if (sWsDraggingWeather && stepDx != 0)
        {
          scrollWeatherRibbonByPx((float)(-stepDx), false);
        }
      }
      sWsCurrX = tx;
      sWsCurrY = ty;
    }
  }
  else if (sWsTouchActive)
  {
    sWsTouchActive = false;
    if (sWsDraggingWeather)
    {
      sWsDraggingWeather = false;
      float coastVel = (nowMs - sWsPrevMs <= 90UL) ? sWsInstVelPxPerMs : 0.0f;
      releaseWeatherRibbonWithVelocity(coastVel);
      sWsSwipeDir = 0;
      return;
    }
    int16_t dx = (int16_t)sWsCurrX - (int16_t)sWsStartX;
    int16_t dy = (int16_t)sWsCurrY - (int16_t)sWsStartY;
    if (abs(dy) > 55 && abs(dy) > abs(dx))
    {
      if (dy > 0 && sWsStartY < 90) sWsSwipeDir = 1;
      else if (dy < 0 && sWsStartY > 360) sWsSwipeDir = 2;
    }
    else if (abs(dx) > 90 && abs(dx) > abs(dy))
    {
      sWsSwipeDir = (dx < 0) ? 3 : 4;
    }
  }
}
#endif
