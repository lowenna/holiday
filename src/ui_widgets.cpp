#include "ui_widgets.h"
#include "display_config.h"
#include "audio.h"
#include "gpiopins.h"
extern void playBeep(uint16_t freq, uint16_t durMs);
#include <WiFi.h>
#include <WebServer.h>
#include <qrcode.h>
#include <vector>
#include <esp_ota_ops.h>

extern TFT_eSPI tft;
extern TFT_eSprite topTimeSprite;
extern WebServer otaServer;
extern uint8_t &gCpuLoad0Pct;
extern uint8_t &gCpuLoad1Pct;
extern bool getTouchPixel(uint16_t &x, uint16_t &y);
extern void updateCpuAndLoopStats(uint32_t localLoops, uint32_t localPeakMs);

// Displays a full-screen or top-bar error message
void showScreenError(const char *title, const char *detail, bool fullScreen, unsigned long pauseMs)
{
  Serial.printf("[ERROR] %s: %s\n", title, detail);
  const uint8_t fnt = (DISP_W >= 600) ? 4 : 2;
  const int16_t hdrH = (DISP_W >= 600) ? 44 : 24;

  if (fullScreen)
  {
    tft.fillScreen(TFT_BLACK);
    tft.fillRect(0, 0, DISP_W, hdrH, TFT_RED);
    tft.setTextColor(TFT_WHITE, TFT_RED);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(title, DISP_W / 2, hdrH / 2, fnt);

    tft.setTextColor(TFT_YELLOW, TFT_BLACK);
    tft.setTextDatum(TL_DATUM);
    tft.setTextFont(fnt);
    tft.setTextSize(1);
    tft.setCursor(16, hdrH + 16);
    tft.println(detail);
  }
  else
  {
    topTimeSprite.fillSprite(TFT_RED);
    topTimeSprite.setTextColor(TFT_WHITE, TFT_RED);
    topTimeSprite.drawCentreString(detail, DISP_W / 2, 2, fnt);
    topTimeSprite.pushSprite(0, 0);
  }

  if (pauseMs > 0)
    delay(pauseMs);
}

// Draws the unified top header bar with cyan accent pill and optional right badge
void drawModernHeader(const char *title, const char *badgeText)
{
  const bool big = (DISP_W >= 600);
  const int16_t hdrH = big ? 48 : 28;
  tft.fillRect(0, 0, DISP_W, hdrH, 0x0842);
  tft.drawFastHLine(0, hdrH, DISP_W, 0x1A52);
  tft.fillRoundRect(big ? 10 : 6, big ? 8 : 5, big ? 5 : 3, hdrH - (big ? 16 : 10), 2, 0x07FF);

#ifdef BOARD_WAVESHARE_43C
  if (big) {
    tft.setFreeFont(&fonts::DejaVu24);
    tft.setTextSize(1);
    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_WHITE, 0x0842);
    tft.drawString(title ? title : "", 24, hdrH / 2);
    if (badgeText && strlen(badgeText) > 0) {
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(0x07FF, 0x0842);
      tft.drawString(badgeText, DISP_W - 18, hdrH / 2);
    }
    tft.setFreeFont(nullptr);
    tft.setTextDatum(TL_DATUM);
    return;
  }
#endif

  tft.setFreeFont(nullptr);
  tft.setTextSize(1);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(TFT_WHITE, 0x0842);
  tft.drawString(title ? title : "", big ? 24 : 14, hdrH / 2, big ? 4 : 2);
  if (badgeText && strlen(badgeText) > 0) {
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(0x07FF, 0x0842);
    tft.drawString(badgeText, DISP_W - (big ? 18 : 10), hdrH / 2, big ? 4 : 2);
  }
  tft.setTextDatum(TL_DATUM);
}

// Draws a rounded modern UI button with centered label
void drawModernButton(int16_t x, int16_t y, int16_t w, int16_t h,
                      const String &label, uint16_t fillCol, uint16_t borderCol, uint16_t textCol)
{
  const uint8_t fnt = (h >= 44) ? 4 : 2;
  tft.fillRoundRect(x, y, w, h, 8, fillCol);
  tft.drawRoundRect(x, y, w, h, 8, borderCol);
  tft.setFreeFont(nullptr);
  tft.setTextFont(fnt);
  tft.setTextSize(1);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(textCol, fillCol);
  tft.drawString(label, x + (w / 2), y + (h / 2), fnt);
  tft.setTextDatum(TL_DATUM);
}

// Renders a scannable QR code inside a white quiet-zone card
void drawQrCodeCard(int16_t cardX, int16_t cardY, int16_t cardSize, const String &payload)
{
  QRCode qrcode;
  uint8_t version = 3;
  std::vector<uint8_t> qrcodeData(qrcode_getBufferSize(version));
  qrcode_initText(&qrcode, qrcodeData.data(), version, ECC_LOW, payload.c_str());

  tft.fillRoundRect(cardX, cardY, cardSize, cardSize, 8, TFT_WHITE);
  tft.drawRoundRect(cardX, cardY, cardSize, cardSize, 8, UI_ACCENT);

  int scale = max(2, (cardSize - 14) / qrcode.size);
  int qrPixelSize = qrcode.size * scale;
  int offsetX = cardX + ((cardSize - qrPixelSize) / 2);
  int offsetY = cardY + ((cardSize - qrPixelSize) / 2);

  for (uint8_t y = 0; y < qrcode.size; y++)
  {
    for (uint8_t x = 0; x < qrcode.size; x++)
    {
      if (qrcode_getModule(&qrcode, x, y))
        tft.fillRect(offsetX + (x * scale), offsetY + (y * scale), scale, scale, TFT_BLACK);
    }
  }
}

// Draws a live telemetry sparkline history card
void drawMiniSparkCard(int16_t x, int16_t y, int16_t w, int16_t h,
                       const char *title, const String &valStr, uint16_t lineCol,
                       const uint8_t *hist, int count, int headIdx, int capacity)
{
  tft.fillRoundRect(x, y, w, h, 7, UI_CARD);
  tft.drawRoundRect(x, y, w, h, 7, UI_BORDER);

  tft.setFreeFont(nullptr);
  tft.setTextFont(1);
  tft.setTextSize(1);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
  tft.drawString(title, x + 7, y + 5, 1);

  tft.setTextDatum(TR_DATUM);
  tft.setTextColor(lineCol, UI_CARD);
  tft.drawString(valStr, x + w - 7, y + 5, 1);
  tft.setTextDatum(TL_DATUM);

  const int16_t gx = x + 6, gy = y + 18, gw = w - 12, gh = h - 23;
  tft.drawFastHLine(gx, gy + (gh / 2), gw, UI_CARD_ALT);
  if (count < 2)
    return;

  int startIdx = (headIdx - count + capacity) % capacity;
  for (int i = 1; i < count; i++)
  {
    int idx0 = (startIdx + i - 1) % capacity;
    int idx1 = (startIdx + i) % capacity;
    int x0 = gx + ((i - 1) * (gw - 1)) / (capacity - 1);
    int x1 = gx + (i * (gw - 1)) / (capacity - 1);
    int y0 = gy + gh - 1 - ((int)hist[idx0] * (gh - 2)) / 100;
    int y1 = gy + gh - 1 - ((int)hist[idx1] * (gh - 2)) / 100;
    tft.drawLine(x0, y0, x1, y1, lineCol);
    if (i == count - 1)
      tft.fillCircle(x1, y1, 2, TFT_WHITE);
  }
}

// Opens the interactive 4-card live telemetry System Monitor screen
void showSystemMonitorScreen()
{
  drawModernHeader("System Monitor");
  const esp_partition_t *runPart = esp_ota_get_running_partition();
  String slotBadge = (runPart ? String(runPart->label) : String("app0")) + " | " + String(temperatureRead(), 0) + "C";

  const bool big = (DISP_W >= 600);
  const uint8_t fnt = big ? 4 : 2;
  const int16_t hdrH = big ? 48 : 28;
  const int16_t footY = DISP_H - (big ? 74 : 51);
  const int16_t backW = big ? 160 : 86;
  const int16_t backH = big ? 52 : 34;
  const int16_t backX = DISP_W - backW - (big ? 20 : 10);
  const int16_t backY = footY + (big ? 12 : 8);

  tft.setFreeFont(nullptr);
  tft.setTextFont(fnt);
  tft.setTextSize(1);
  tft.setTextDatum(MR_DATUM);
  tft.setTextColor(UI_ACCENT, UI_CARD);
  tft.drawString(slotBadge, DISP_W - 14, hdrH / 2, fnt);
  tft.setTextDatum(ML_DATUM);
  tft.drawFastHLine(12, footY, DISP_W - 24, UI_BORDER);
  tft.setTextColor(UI_TEXT_MUTED, UI_BG);
  tft.drawString("Live Telemetry", 16, backY + (backH / 2), fnt);
  tft.setTextDatum(TL_DATUM);

  drawModernButton(backX, backY, backW, backH, "Back", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);

  constexpr int CAP = 36;
  uint8_t hCpu0[CAP] = {}, hCpu1[CAP] = {}, hHeap[CAP] = {}, hRssi[CAP] = {};
  int count = 0, head = 0;
  unsigned long lastTickMs = 0;
  uint32_t localLoops = 0;
  float localPeakMs = 0.0f;
  bool wasTouching = true;
  uint16_t tx, ty;

  const int16_t pad = big ? 20 : 10;
  const int16_t gap = big ? 16 : 8;
  const int16_t cW = (DISP_W - (pad * 2) - gap) / 2;
  const int16_t topY = hdrH + (big ? 16 : 7);
  const int16_t cH = ((footY - topY - (big ? 16 : 8)) - gap) / 2;

  while (true)
  {
    unsigned long loopStartUs = micros();
    otaServer.handleClient();
    LcarsAudio::update();

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching &&
        tx >= backX && tx <= (backX + backW) && ty >= backY && ty <= (backY + backH))
    {
      playBeep(880, 60);
      break;
    }
    wasTouching = touching;

    unsigned long now = millis();
    if (lastTickMs == 0 || (now - lastTickMs >= 1000UL))
    {
      if (lastTickMs != 0)
        updateCpuAndLoopStats(localLoops, localPeakMs);
      lastTickMs = now;
      localLoops = 0;
      localPeakMs = 0.0f;

      uint32_t heapFree = ESP.getFreeHeap();
      int heapPct = constrain((int)((heapFree * 100UL) / max(1U, ESP.getHeapSize())), 0, 100);
      int rssi = WiFi.RSSI();
      hCpu0[head] = gCpuLoad0Pct;
      hCpu1[head] = gCpuLoad1Pct;
      hHeap[head] = (uint8_t)heapPct;
      hRssi[head] = (uint8_t)constrain(map(rssi, -95, -45, 0, 100), 0, 100);
      head = (head + 1) % CAP;
      if (count < CAP) count++;

      drawMiniSparkCard(pad, topY, cW, cH, "CORE 0 (WiFi)", String(gCpuLoad0Pct) + "%", UI_ACCENT, hCpu0, count, head, CAP);
      drawMiniSparkCard(pad + cW + gap, topY, cW, cH, "CORE 1 (App)", String(gCpuLoad1Pct) + "%", TFT_GOLD, hCpu1, count, head, CAP);
      drawMiniSparkCard(pad, topY + cH + gap, cW, cH, "FREE HEAP", String(heapFree / 1024) + " KB", UI_SUCCESS, hHeap, count, head, CAP);
      drawMiniSparkCard(pad + cW + gap, topY + cH + gap, cW, cH, "WI-FI RSSI", String(rssi) + " dBm", TFT_MAGENTA, hRssi, count, head, CAP);
    }
    delay(15);
    localLoops++;
    localPeakMs = max(localPeakMs, (float)(micros() - loopStartUs) / 1000.0f);
  }
}

