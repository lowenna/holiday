#ifdef BOARD_WAVESHARE_43C
#include "markets.h"
#include "waveshare_43c_hal.h"
#include "display_config.h"
#include "ui_widgets.h"
#include "touch_backlight.h"
#include "audio.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern volatile bool gAbortActiveSubScreen;

struct StockQuote {
  char symbol[16];
  char name[24];
  char currency[6];
  float price;
  float prevClose;
  float dayLow;
  float dayHigh;
  float spark[10];
  int sparkCount;
  bool isPence;
  bool valid;
};

static StockQuote sQuotes[6];
static int sQuoteCount = 6;
static char sTickersCsv[128] = "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L";
static bool sShowFx = true;
static float sGbpUsd = 0.0f;
static float sGbpUsdPrev = 0.0f;
static bool sFxValid = false;
static unsigned long sLastFetchMs = 0;
static bool sConfigLoaded = false;

static const char *lookupFriendlyName(const char *sym) {
  if (strcmp(sym, "MSFT") == 0) return "Microsoft";
  if (strcmp(sym, "AMZN") == 0) return "Amazon";
  if (strcmp(sym, "AAPL") == 0) return "Apple";
  if (strcmp(sym, "KO") == 0) return "Coca-Cola";
  if (strcmp(sym, "LGEN.L") == 0) return "Legal & General";
  if (strcmp(sym, "SSE.L") == 0) return "SSE plc";
  if (strcmp(sym, "NVDA") == 0) return "NVIDIA";
  if (strcmp(sym, "GOOGL") == 0) return "Alphabet";
  if (strcmp(sym, "META") == 0) return "Meta";
  if (strcmp(sym, "TSLA") == 0) return "Tesla";
  if (strcmp(sym, "BARC.L") == 0) return "Barclays";
  if (strcmp(sym, "LLOY.L") == 0) return "Lloyds";
  if (strcmp(sym, "BP.L") == 0) return "BP plc";
  if (strcmp(sym, "SHEL.L") == 0) return "Shell";
  if (strcmp(sym, "AZN.L") == 0) return "AstraZeneca";
  if (strcmp(sym, "HSBA.L") == 0) return "HSBC";
  return sym;
}

static void parseTickersIntoSlots() {
  for (int i = 0; i < 6; i++) {
    memset(&sQuotes[i], 0, sizeof(StockQuote));
  }
  sQuoteCount = 0;
  String csv = String(sTickersCsv);
  int start = 0;
  while (start < (int)csv.length() && sQuoteCount < 6) {
    int comma = csv.indexOf(',', start);
    String tok = (comma < 0) ? csv.substring(start) : csv.substring(start, comma);
    tok.trim();
    tok.toUpperCase();
    if (tok.length() > 0) {
      strncpy(sQuotes[sQuoteCount].symbol, tok.c_str(), sizeof(sQuotes[sQuoteCount].symbol) - 1);
      strncpy(sQuotes[sQuoteCount].name, lookupFriendlyName(sQuotes[sQuoteCount].symbol), sizeof(sQuotes[sQuoteCount].name) - 1);
      sQuoteCount++;
    }
    if (comma < 0) break;
    start = comma + 1;
  }
  if (sQuoteCount == 0) {
    strcpy(sTickersCsv, "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L");
    parseTickersIntoSlots();
  }
}

void loadMarketsConfig() {
  if (sConfigLoaded) return;
  Preferences p;
  if (p.begin("markets", true)) {
    String saved = p.getString("tickers", "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L");
    sShowFx = p.getBool("show_fx", true);
    p.end();
    saved.trim();
    if (saved.length() > 0) {
      strncpy(sTickersCsv, saved.c_str(), sizeof(sTickersCsv) - 1);
      sTickersCsv[sizeof(sTickersCsv) - 1] = '\0';
    }
  }
  parseTickersIntoSlots();
  sConfigLoaded = true;
}

void saveMarketsConfig(const String &tickersCsv, bool showFx) {
  String clean = tickersCsv;
  clean.trim();
  clean.toUpperCase();
  if (clean.length() == 0) clean = "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L";
  strncpy(sTickersCsv, clean.c_str(), sizeof(sTickersCsv) - 1);
  sTickersCsv[sizeof(sTickersCsv) - 1] = '\0';
  sShowFx = showFx;

  Preferences p;
  if (p.begin("markets", false)) {
    p.putString("tickers", String(sTickersCsv));
    p.putBool("show_fx", sShowFx);
    p.end();
  }
  parseTickersIntoSlots();
  sConfigLoaded = true;
  sLastFetchMs = 0;
}

String getMarketsConfigJson() {
  loadMarketsConfig();
  String j = "{\"tickers\":\"";
  j += String(sTickersCsv);
  j += "\",\"showFx\":";
  j += (sShowFx ? "true" : "false");
  j += "}";
  return j;
}

static bool extractJsonFloat(const String &src, const char *key, float &outVal) {
  String pat = String("\"") + key + "\":";
  int idx = src.indexOf(pat);
  if (idx < 0) return false;
  idx += pat.length();
  while (idx < (int)src.length() && (src[idx] == ' ' || src[idx] == '"')) idx++;
  int end = idx;
  while (end < (int)src.length() && (isdigit((unsigned char)src[end]) || src[end] == '.' || src[end] == '-')) end++;
  if (end <= idx) return false;
  outVal = src.substring(idx, end).toFloat();
  return true;
}

static bool extractJsonStr(const String &src, const char *key, char *outBuf, size_t maxLen) {
  String pat = String("\"") + key + "\":\"";
  int idx = src.indexOf(pat);
  if (idx < 0) return false;
  idx += pat.length();
  int end = src.indexOf('"', idx);
  if (end <= idx) return false;
  String val = src.substring(idx, end);
  strncpy(outBuf, val.c_str(), maxLen - 1);
  outBuf[maxLen - 1] = '\0';
  return true;
}

static void fetchGbpUsdRate() {
  if (!sShowFx || WiFi.status() != WL_CONNECTED) return;
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(5000);
  HTTPClient http;
  if (http.begin(client, "https://api.frankfurter.dev/v1/latest?base=GBP&symbols=USD")) {
    int code = http.GET();
    if (code == 200) {
      String body = http.getString();
      float usd = 0.0f;
      if (extractJsonFloat(body, "USD", usd) && usd > 0.1f) {
        if (sFxValid && sGbpUsd > 0.1f) sGbpUsdPrev = sGbpUsd;
        else sGbpUsdPrev = usd;
        sGbpUsd = usd;
        sFxValid = true;
      }
    }
    http.end();
  }
}

static void fetchSingleStockQuote(StockQuote &q) {
  if (WiFi.status() != WL_CONNECTED || strlen(q.symbol) == 0) return;
  WiFiClientSecure client;
  client.setInsecure();
  client.setTimeout(5000);
  HTTPClient http;
  http.setUserAgent("Mozilla/5.0");
  String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") + String(q.symbol) + "?interval=1d&range=5d";
  if (http.begin(client, url)) {
    int code = http.GET();
    if (code == 200) {
      String body = http.getString();
      float price = 0.0f, prev = 0.0f, lo = 0.0f, hi = 0.0f;
      char cur[8] = "USD";
      extractJsonStr(body, "currency", cur, sizeof(cur));
      bool gotPrice = extractJsonFloat(body, "regularMarketPrice", price);
      bool gotPrev = extractJsonFloat(body, "chartPreviousClose", prev);
      if (!gotPrev) gotPrev = extractJsonFloat(body, "previousClose", prev);
      extractJsonFloat(body, "regularMarketDayLow", lo);
      extractJsonFloat(body, "regularMarketDayHigh", hi);

      char longName[32] = "";
      if (extractJsonStr(body, "shortName", longName, sizeof(longName)) && strlen(longName) > 0) {
        strncpy(q.name, longName, sizeof(q.name) - 1);
        q.name[sizeof(q.name) - 1] = '\0';
      }

      if (gotPrice && price > 0.0f) {
        q.price = price;
        q.prevClose = (gotPrev && prev > 0.0f) ? prev : price;
        q.dayLow = (lo > 0.0f) ? lo : price;
        q.dayHigh = (hi > 0.0f) ? hi : price;
        strncpy(q.currency, cur, sizeof(q.currency) - 1);
        q.isPence = (strcmp(cur, "GBp") == 0);

        q.sparkCount = 0;
        int cIdx = body.indexOf("\"close\":[");
        if (cIdx >= 0) {
          cIdx += 9;
          int cEnd = body.indexOf(']', cIdx);
          if (cEnd > cIdx) {
            String arr = body.substring(cIdx, cEnd);
            int pStart = 0;
            while (pStart < (int)arr.length() && q.sparkCount < 10) {
              int cm = arr.indexOf(',', pStart);
              String item = (cm < 0) ? arr.substring(pStart) : arr.substring(pStart, cm);
              item.trim();
              if (item.length() > 0 && item != "null") {
                float v = item.toFloat();
                if (v > 0.0f) q.spark[q.sparkCount++] = v;
              }
              if (cm < 0) break;
              pStart = cm + 1;
            }
          }
        }
        if (q.sparkCount < 2) {
          q.spark[0] = q.prevClose;
          q.spark[1] = q.price;
          q.sparkCount = 2;
        }
        q.valid = true;
      }
    }
    http.end();
  }
}

static void refreshAllMarketsData(bool drawProgress) {
  loadMarketsConfig();
  if (drawProgress) {
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(UI_ACCENT, UI_BG);
    tft.drawString("Syncing...", DISP_W - 24, 24, 2);
    tft.setTextDatum(TL_DATUM);
  }
  fetchGbpUsdRate();
  for (int i = 0; i < sQuoteCount; i++) {
    otaServer.handleClient();
    fetchSingleStockQuote(sQuotes[i]);
  }
  sLastFetchMs = millis();
}

static void formatPriceText(const StockQuote &q, char *outBuf, size_t len) {
  if (!q.valid) {
    snprintf(outBuf, len, "--.--");
    return;
  }
  if (q.isPence) {
    snprintf(outBuf, len, "%.1fp", q.price);
  } else if (strcmp(q.currency, "GBP") == 0) {
    snprintf(outBuf, len, "GBP %.2f", q.price);
  } else if (strcmp(q.currency, "EUR") == 0) {
    snprintf(outBuf, len, "EUR %.2f", q.price);
  } else {
    snprintf(outBuf, len, "$%.2f", q.price);
  }
}

static void drawStockSparkline(int16_t x, int16_t y, int16_t w, int16_t h, const StockQuote &q, uint16_t col) {
  if (!q.valid || q.sparkCount < 2) return;
  float minV = q.spark[0], maxV = q.spark[0];
  for (int i = 1; i < q.sparkCount; i++) {
    if (q.spark[i] < minV) minV = q.spark[i];
    if (q.spark[i] > maxV) maxV = q.spark[i];
  }
  float span = maxV - minV;
  if (span < 0.0001f) span = 1.0f;

  for (int i = 0; i < q.sparkCount - 1; i++) {
    int16_t x0 = x + (int16_t)lroundf((float)i * (w - 1) / (float)(q.sparkCount - 1));
    int16_t x1 = x + (int16_t)lroundf((float)(i + 1) * (w - 1) / (float)(q.sparkCount - 1));
    int16_t y0 = y + h - 2 - (int16_t)lroundf(((q.spark[i] - minV) / span) * (h - 4));
    int16_t y1 = y + h - 2 - (int16_t)lroundf(((q.spark[i + 1] - minV) / span) * (h - 4));
    tft.drawLine(x0, y0, x1, y1, col);
    tft.drawLine(x0, y0 + 1, x1, y1 + 1, col);
  }
}

static void renderMarketsGrid() {
  tft.fillScreen(UI_BG);
  drawModernHeader("Markets & FX", nullptr);

  if (sShowFx) {
    int16_t pillW = 248, pillH = 32;
    int16_t pillX = DISP_W - pillW - 18, pillY = 8;
    tft.fillRoundRect(pillX, pillY, pillW, pillH, 10, 0x0B26);
    tft.drawRoundRect(pillX, pillY, pillW, pillH, 10, UI_SUCCESS);
    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(TFT_WHITE, 0x0B26);
    char fxBuf[36];
    if (sFxValid) snprintf(fxBuf, sizeof(fxBuf), "GBP/USD  %.4f", sGbpUsd);
    else snprintf(fxBuf, sizeof(fxBuf), "GBP/USD  --.--");
    tft.drawString(fxBuf, pillX + pillW / 2, pillY + pillH / 2, 2);
    tft.setTextDatum(TL_DATUM);
  }

  const int16_t startX = 18;
  const int16_t startY = 58;
  const int16_t gapX = 14;
  const int16_t gapY = 12;
  const int16_t cardW = (DISP_W - (startX * 2) - gapX) / 2;
  const int16_t cardH = 108;

  for (int i = 0; i < sQuoteCount && i < 6; i++) {
    int colIdx = i % 2;
    int rowIdx = i / 2;
    int16_t cx = startX + colIdx * (cardW + gapX);
    int16_t cy = startY + rowIdx * (cardH + gapY);

    const StockQuote &q = sQuotes[i];
    float pct = (q.valid && q.prevClose > 0.0f) ? (((q.price - q.prevClose) / q.prevClose) * 100.0f) : 0.0f;
    bool isUp = (pct >= 0.0f);
    uint16_t deltaCol = !q.valid ? UI_TEXT_MUTED : (isUp ? UI_SUCCESS : UI_DANGER);

    tft.fillRoundRect(cx, cy, cardW, cardH, 12, UI_CARD);
    tft.drawRoundRect(cx, cy, cardW, cardH, 12, UI_BORDER);

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString(q.symbol, cx + 14, cy + 12, 4);

    int16_t symW = tft.textWidth(q.symbol, 4);
    tft.setTextColor(UI_TEXT_MUTED, UI_CARD);
    String nm = String(q.name);
    while (nm.length() > 3 && tft.textWidth(nm, 2) > (cardW - symW - 135)) {
      nm.remove(nm.length() - 1);
    }
    tft.drawString(nm, cx + 22 + symW, cy + 18, 2);

    char pBuf[24];
    formatPriceText(q, pBuf, sizeof(pBuf));
    tft.setTextColor(TFT_WHITE, UI_CARD);
    tft.drawString(pBuf, cx + 14, cy + 56, 4);

    int16_t prW = tft.textWidth(pBuf, 4);
    char dBuf[20];
    if (q.valid) snprintf(dBuf, sizeof(dBuf), "%s%.2f%%", isUp ? "+" : "", pct);
    else snprintf(dBuf, sizeof(dBuf), "Loading");
    tft.setTextColor(deltaCol, UI_CARD);
    tft.drawString(dBuf, cx + 22 + prW, cy + 62, 2);

    drawStockSparkline(cx + cardW - 104, cy + 36, 88, 52, q, deltaCol);
  }

  int16_t footY = DISP_H - 54;
  drawModernButton(18, footY, 150, 42, "Refresh", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);
  drawModernButton(DISP_W - 168, footY, 150, 42, "Back", UI_DANGER_DK, UI_DANGER, TFT_WHITE);
}

static void showStockDetailModal(const StockQuote &q) {
  int16_t mw = 480, mh = 250;
  int16_t mx = (DISP_W - mw) / 2, my = (DISP_H - mh) / 2;
  tft.fillRoundRect(mx, my, mw, mh, 14, UI_CARD_ALT);
  tft.drawRoundRect(mx, my, mw, mh, 14, UI_ACCENT);

  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD_ALT);
  tft.drawString(String(q.symbol) + " - " + String(q.name), mx + 20, my + 18, 4);

  char line1[48], line2[48], line3[48];
  if (q.isPence) {
    snprintf(line1, sizeof(line1), "Last: %.1fp   Prev: %.1fp", q.price, q.prevClose);
    snprintf(line2, sizeof(line2), "Day Range: %.1fp - %.1fp", q.dayLow, q.dayHigh);
  } else {
    snprintf(line1, sizeof(line1), "Last: %.2f %s   Prev: %.2f", q.price, q.currency, q.prevClose);
    snprintf(line2, sizeof(line2), "Day Range: %.2f - %.2f", q.dayLow, q.dayHigh);
  }
  float pct = (q.prevClose > 0.0f) ? (((q.price - q.prevClose) / q.prevClose) * 100.0f) : 0.0f;
  snprintf(line3, sizeof(line3), "Change: %s%.2f%%", pct >= 0.0f ? "+" : "", pct);

  tft.setTextColor(UI_TEXT_MUTED, UI_CARD_ALT);
  tft.drawString(line1, mx + 20, my + 68, 4);
  tft.drawString(line2, mx + 20, my + 108, 4);
  tft.setTextColor(pct >= 0.0f ? UI_SUCCESS : UI_DANGER, UI_CARD_ALT);
  tft.drawString(line3, mx + 20, my + 148, 4);

  drawModernButton(mx + (mw - 140) / 2, my + mh - 52, 140, 38, "Close", UI_ACCENT_DK, UI_ACCENT, TFT_WHITE);

  delay(200);
  uint16_t tx = 0, ty = 0;
  unsigned long opened = millis();
  while (millis() - opened < 15000UL) {
    otaServer.handleClient();
    LcarsAudio::update();
    if (getTouchPixel(tx, ty)) {
      LcarsAudio::beepLow();
      delay(180);
      break;
    }
    delay(20);
  }
}

void openMarketsScreen() {
  loadMarketsConfig();
  gAbortActiveSubScreen = false;
  renderMarketsGrid();

  if (sLastFetchMs == 0 || (millis() - sLastFetchMs) > 300000UL) {
    refreshAllMarketsData(true);
    renderMarketsGrid();
  }

  uint16_t tx = 0, ty = 0;
  bool wasTouching = true;
  while (!gAbortActiveSubScreen) {
    otaServer.handleClient();
    LcarsAudio::update();

    if (WiFi.status() == WL_CONNECTED && (millis() - sLastFetchMs) > 300000UL) {
      refreshAllMarketsData(true);
      renderMarketsGrid();
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching) {
      lastBacklightBoostMs = millis();
      int16_t footY = DISP_H - 54;
      if (ty >= footY && ty <= footY + 42) {
        if (tx >= 18 && tx <= 168) {
          LcarsAudio::beepHigh();
          refreshAllMarketsData(true);
          renderMarketsGrid();
        } else if (tx >= DISP_W - 168 && tx <= DISP_W - 18) {
          LcarsAudio::beepLow();
          break;
        }
      } else if (sShowFx && ty <= 46 && tx >= DISP_W - 270) {
        LcarsAudio::beepHigh();
        refreshAllMarketsData(true);
        renderMarketsGrid();
      } else if (ty >= 58 && ty <= 410) {
        int colIdx = (tx < DISP_W / 2) ? 0 : 1;
        int rowIdx = (ty - 58) / 120;
        int idx = rowIdx * 2 + colIdx;
        if (idx >= 0 && idx < sQuoteCount && sQuotes[idx].valid) {
          LcarsAudio::beepHigh();
          showStockDetailModal(sQuotes[idx]);
          renderMarketsGrid();
        }
      }
    }
    wasTouching = touching;
    delay(20);
  }
}
#endif