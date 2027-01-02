#ifdef BOARD_WAVESHARE_43C
#include "markets.h"
#include "waveshare_43c_hal.h"
#include "display_config.h"
#include "ui_widgets.h"
#include "touch_backlight.h"
#include "audio.h"
#include "NotoSansBold24Full.h"
#include "NotoSansBold36.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <Preferences.h>
#include <WebServer.h>
#include <esp_heap_caps.h>

extern TFT_eSPI tft;
extern WebServer otaServer;
extern volatile bool gAbortActiveSubScreen;

static constexpr int MAX_SPARK_PTS = 40;
static constexpr int NUM_TIMEFRAMES = 6;

struct SparkSeries {
  float pts[MAX_SPARK_PTS];
  int count;
  float refBaseline;
  unsigned long fetchedMs;
  bool valid;
};

struct StockQuote {
  char symbol[16];
  char name[24];
  char currency[6];
  float price;
  float prevClose;
  float dayLow;
  float dayHigh;
  float fiftyTwoWkLow;
  float fiftyTwoWkHigh;
  bool isPence;
  bool valid;
  SparkSeries series[NUM_TIMEFRAMES];
};

static StockQuote *sQuotes = nullptr;
static int sQuoteCount = 6;
static char sTickersCsv[128] = "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L";
static bool sShowFx = true;
static float sGbpUsd = 0.0f;
static bool sFxValid = false;
static unsigned long sLastFxFetchMs = 0;
static bool sConfigLoaded = false;

static int sTimeframeIdx = 1; // 0=1D, 1=1W, 2=1M, 3=YTD, 4=1Y, 5=5Y
static int sMetricMode = 0;   // 0=% Chg, 1=Val Chg, 2=Range

static volatile bool sBgFetchRunning = false;
static volatile int sRequestedTf = -1;
static volatile bool sNeedsRedraw = false;
static portMUX_TYPE sMarketsMux = portMUX_INITIALIZER_UNLOCKED;

static const char *kTfLabels[NUM_TIMEFRAMES] = {"1D", "1W", "1M", "YTD", "1Y", "5Y"};
static const char *kTfRanges[NUM_TIMEFRAMES] = {"1d", "5d", "1mo", "ytd", "1y", "5y"};
static const char *kTfIntervals[NUM_TIMEFRAMES] = {"15m", "1h", "1d", "1d", "1wk", "1mo"};
static const char *kMetricLabels[3] = {"% Chg", "Change", "Range"};

static void ensurePsramQuotesAllocated() {
  if (sQuotes != nullptr) return;
  sQuotes = (StockQuote *)heap_caps_malloc(sizeof(StockQuote) * 6, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (sQuotes == nullptr) {
    sQuotes = (StockQuote *)malloc(sizeof(StockQuote) * 6);
  }
  if (sQuotes != nullptr) {
    memset(sQuotes, 0, sizeof(StockQuote) * 6);
  }
}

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

static void cleanCompanyName(const char *raw, char *outBuf, size_t maxLen) {
  String s = String(raw);
  s.replace(", Inc.", "");
  s.replace(" Inc.", "");
  s.replace(" Corporation", "");
  s.replace(" Corp.", "");
  s.replace(" Group plc", "");
  s.replace(" plc", "");
  s.replace(" PLC", "");
  s.trim();
  strncpy(outBuf, s.c_str(), maxLen - 1);
  outBuf[maxLen - 1] = '\0';
}

static void parseTickersIntoSlots() {
  ensurePsramQuotesAllocated();
  if (!sQuotes) return;

  taskENTER_CRITICAL(&sMarketsMux);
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
  taskEXIT_CRITICAL(&sMarketsMux);

  if (sQuoteCount == 0) {
    strcpy(sTickersCsv, "MSFT,AMZN,AAPL,KO,LGEN.L,SSE.L");
    parseTickersIntoSlots();
  }
}

void loadMarketsConfig() {
  ensurePsramQuotesAllocated();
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
  ensurePsramQuotesAllocated();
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
  sLastFxFetchMs = 0;
  sRequestedTf = sTimeframeIdx;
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

static void fetchGbpUsdRateBg() {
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
        taskENTER_CRITICAL(&sMarketsMux);
        sGbpUsd = usd;
        sFxValid = true;
        sLastFxFetchMs = millis();
        taskEXIT_CRITICAL(&sMarketsMux);
        sNeedsRedraw = true;
      }
    }
    http.end();
  }
}

static void fetchSingleStockTimeframeBg(WiFiClientSecure &sharedClient, HTTPClient &sharedHttp, int slotIdx, int tfIdx) {
  if (WiFi.status() != WL_CONNECTED || !sQuotes || slotIdx < 0 || slotIdx >= sQuoteCount) return;
  char sym[16];
  taskENTER_CRITICAL(&sMarketsMux);
  strncpy(sym, sQuotes[slotIdx].symbol, sizeof(sym));
  taskEXIT_CRITICAL(&sMarketsMux);
  if (strlen(sym) == 0) return;

  String url = String("https://query1.finance.yahoo.com/v8/finance/chart/") + String(sym) +
               "?interval=" + String(kTfIntervals[tfIdx]) + "&range=" + String(kTfRanges[tfIdx]);

  if (sharedHttp.begin(sharedClient, url)) {
    int code = sharedHttp.GET();
    if (code == 200) {
      String body = sharedHttp.getString();
      float price = 0.0f, prev = 0.0f, lo = 0.0f, hi = 0.0f, w52Lo = 0.0f, w52Hi = 0.0f;
      char cur[8] = "USD";
      extractJsonStr(body, "currency", cur, sizeof(cur));
      bool gotPrice = extractJsonFloat(body, "regularMarketPrice", price);
      bool gotPrev = extractJsonFloat(body, "chartPreviousClose", prev);
      if (!gotPrev) extractJsonFloat(body, "previousClose", prev);
      extractJsonFloat(body, "regularMarketDayLow", lo);
      extractJsonFloat(body, "regularMarketDayHigh", hi);
      extractJsonFloat(body, "fiftyTwoWeekLow", w52Lo);
      extractJsonFloat(body, "fiftyTwoWeekHigh", w52Hi);

      char rawName[40] = "";
      char cleanName[24] = "";
      bool hasCleanName = false;
      if (extractJsonStr(body, "shortName", rawName, sizeof(rawName)) && strlen(rawName) > 0) {
        cleanCompanyName(rawName, cleanName, sizeof(cleanName));
        hasCleanName = true;
      }

      if (gotPrice && price > 0.0f) {
        float rawPts[160];
        int rawCnt = 0;
        int cIdx = body.indexOf("\"close\":[");
        if (cIdx >= 0) {
          cIdx += 9;
          int cEnd = body.indexOf(']', cIdx);
          if (cEnd > cIdx) {
            String arr = body.substring(cIdx, cEnd);
            int pStart = 0;
            while (pStart < (int)arr.length() && rawCnt < 160) {
              int cm = arr.indexOf(',', pStart);
              String item = (cm < 0) ? arr.substring(pStart) : arr.substring(pStart, cm);
              item.trim();
              if (item.length() > 0 && item != "null") {
                float v = item.toFloat();
                if (v > 0.0f) rawPts[rawCnt++] = v;
              }
              if (cm < 0) break;
              pStart = cm + 1;
            }
          }
        }

        SparkSeries ser;
        memset(&ser, 0, sizeof(SparkSeries));
        if (rawCnt >= 2) {
          int outN = min(rawCnt, MAX_SPARK_PTS);
          for (int k = 0; k < outN; k++) {
            int srcIdx = (int)lroundf((float)k * (float)(rawCnt - 1) / (float)(outN - 1));
            ser.pts[k] = rawPts[srcIdx];
          }
          ser.count = outN;
        } else {
          ser.pts[0] = (gotPrev && prev > 0.0f) ? prev : price;
          ser.pts[1] = price;
          ser.count = 2;
        }
        ser.refBaseline = (tfIdx == 0 && gotPrev && prev > 0.0f) ? prev : ser.pts[0];
        ser.fetchedMs = millis();
        ser.valid = true;

        taskENTER_CRITICAL(&sMarketsMux);
        StockQuote &q = sQuotes[slotIdx];
        if (hasCleanName && strcmp(q.symbol, "LGEN.L") != 0 && strcmp(q.symbol, "MSFT") != 0 && strcmp(q.symbol, "AMZN") != 0) {
          strncpy(q.name, cleanName, sizeof(q.name) - 1);
          q.name[sizeof(q.name) - 1] = '\0';
        }
        q.price = price;
        if (tfIdx == 0 || q.prevClose <= 0.0f) { q.prevClose = (gotPrev && prev > 0.0f) ? prev : price; }
        q.dayLow = (lo > 0.0f) ? lo : price;
        q.dayHigh = (hi > 0.0f) ? hi : price;
        q.fiftyTwoWkLow = (w52Lo > 0.0f) ? w52Lo : q.dayLow;
        q.fiftyTwoWkHigh = (w52Hi > 0.0f) ? w52Hi : q.dayHigh;
        strncpy(q.currency, cur, sizeof(q.currency) - 1);
        q.isPence = (strcmp(cur, "GBp") == 0);
        q.valid = true;
        q.series[tfIdx] = ser;
        taskEXIT_CRITICAL(&sMarketsMux);

        sNeedsRedraw = true;
      }
    }
    sharedHttp.end();
  }
}

static void marketsBgTask(void *pv) {
  (void)pv;
  WiFiClientSecure sharedClient;
  sharedClient.setInsecure();
  sharedClient.setTimeout(5000);
  HTTPClient sharedHttp;
  sharedHttp.setReuse(true);
  sharedHttp.setUserAgent("Mozilla/5.0");

  while (true) {
    if (WiFi.status() == WL_CONNECTED && sQuotes != nullptr) {
      if (sShowFx && (!sFxValid || (millis() - sLastFxFetchMs) > 300000UL)) {
        fetchGbpUsdRateBg();
      }

      int targetTf = (sRequestedTf >= 0) ? sRequestedTf : sTimeframeIdx;
      sRequestedTf = -1;

      for (int i = 0; i < sQuoteCount; i++) {
        if (sRequestedTf >= 0 && sRequestedTf != targetTf) {
          break; // User switched timeframe; pivot immediately to new timeframe
        }
        bool needsFetch = false;
        taskENTER_CRITICAL(&sMarketsMux);
        SparkSeries &ser = sQuotes[i].series[targetTf];
        if (!sQuotes[i].valid || !ser.valid || (millis() - ser.fetchedMs) > 300000UL) {
          needsFetch = true;
        }
        taskEXIT_CRITICAL(&sMarketsMux);

        if (needsFetch) {
          fetchSingleStockTimeframeBg(sharedClient, sharedHttp, i, targetTf);
          vTaskDelay(pdMS_TO_TICKS(15));
        }
      }

      // Silently warm-cache remaining timeframes in the background so switching is instant
      if (sRequestedTf < 0) {
        for (int tf = 0; tf < NUM_TIMEFRAMES; tf++) {
          if (sRequestedTf >= 0) break;
          for (int i = 0; i < sQuoteCount; i++) {
            if (sRequestedTf >= 0) break;
            bool stale = false;
            taskENTER_CRITICAL(&sMarketsMux);
            SparkSeries &ser = sQuotes[i].series[tf];
            if (!ser.valid || (millis() - ser.fetchedMs) > 300000UL) stale = true;
            taskEXIT_CRITICAL(&sMarketsMux);
            if (stale) {
              fetchSingleStockTimeframeBg(sharedClient, sharedHttp, i, tf);
              vTaskDelay(pdMS_TO_TICKS(25));
            }
          }
        }
      }
    }
    if (sRequestedTf < 0) {
      vTaskDelay(pdMS_TO_TICKS(250));
    }
  }
}

static void startMarketsBgTaskIfNeeded() {
  ensurePsramQuotesAllocated();
  if (sBgFetchRunning) return;
  sBgFetchRunning = true;
  xTaskCreatePinnedToCore(marketsBgTask, "mktBgTask", 8192, nullptr, 1, nullptr, 0);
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
    snprintf(outBuf, len, "USD %.2f", q.price);
  }
}

static void formatMetricText(const StockQuote &q, int mode, char *out, size_t outSz)
{
  int tf = sTimeframeIdx;
  if (tf < 0 || tf >= NUM_TIMEFRAMES) tf = 0;
  const float *pts = q.series[tf].pts;
  int ptCnt = q.series[tf].count;
  float endPrice = (ptCnt > 0 && pts[ptCnt - 1] > 0.0f) ? pts[ptCnt - 1] : q.price;
  if (tf == 0 && q.price > 0.0f) endPrice = q.price;
  float refPrice = q.prevClose;
  if (tf > 0 && ptCnt > 0 && pts[0] > 0.0f) {
    refPrice = pts[0];
  } else if ((refPrice <= 0.0f) && ptCnt > 1 && pts[0] > 0.0f) {
    refPrice = pts[0];
  }
  float diff = (refPrice > 0.0f) ? (endPrice - refPrice) : 0.0f;
  float pct = (refPrice > 0.0f) ? ((diff / refPrice) * 100.0f) : 0.0f;
  bool up = (diff >= 0.0f);

  if (mode == 0) {
    snprintf(out, outSz, "%s%.2f%%", up ? "+" : "", pct);
  } else if (mode == 1) {
    if (q.isPence) {
      snprintf(out, outSz, "%s%.1fp", up ? "+" : "", diff);
    } else {
      snprintf(out, outSz, "%s%.2f", up ? "+" : "", diff);
    }
  } else {
    if (q.isPence) {
      snprintf(out, outSz, "%.0f-%.0fp", q.dayLow, q.dayHigh);
    } else {
      snprintf(out, outSz, "%.1f-%.1f", q.dayLow, q.dayHigh);
    }
  }
}

static void drawAppleStockChart(TFT_eSprite &dst, int16_t x, int16_t y, int16_t w, int16_t h, const StockQuote &q, int tfIdx, uint16_t lineCol) {
  int16_t leftAxisX = x;
  int16_t botAxisY = y + h - 1;
  int16_t plotX = x + 2;
  int16_t plotY = y + 2;
  int16_t plotW = w - 4;
  int16_t plotH = h - 4;

  // Higher-contrast Y/X axes and horizontal reference lines
  dst.drawFastVLine(leftAxisX, y, h, 0x7BEF);
  dst.drawFastHLine(leftAxisX, botAxisY, w, 0x7BEF);
  for (int g = 1; g <= 3; g++) {
    int16_t gy = plotY + (plotH * g) / 4;
    dst.drawFastHLine(plotX, gy, plotW, 0x3186);
  }

  const SparkSeries &ser = q.series[tfIdx];
  if (!q.valid || !ser.valid || ser.count < 2) return;

  float minV = ser.pts[0], maxV = ser.pts[0];
  for (int i = 1; i < ser.count; i++) {
    if (ser.pts[i] < minV) minV = ser.pts[i];
    if (ser.pts[i] > maxV) maxV = ser.pts[i];
  }
  if (ser.refBaseline > 0.0f) {
    if (ser.refBaseline < minV) minV = ser.refBaseline;
    if (ser.refBaseline > maxV) maxV = ser.refBaseline;
  }
  float span = maxV - minV;
  if (span < 0.0001f) span = 1.0f;

  // Dashed baseline (previous close on 1D, range start on 1W..5Y)
  if (ser.refBaseline > 0.0f) {
    int16_t baseY = plotY + plotH - 2 - (int16_t)lroundf(((ser.refBaseline - minV) / span) * (plotH - 4));
    for (int16_t dx = plotX; dx < plotX + plotW - 3; dx += 6) {
      dst.drawFastHLine(dx, baseY, 3, 0xAD55);
    }
  }

  uint16_t fillCol = tft.alphaBlend(55, lineCol, UI_CARD);

  for (int i = 0; i < ser.count - 1; i++) {
    int16_t x0 = plotX + (int16_t)lroundf((float)i * (plotW - 1) / (float)(ser.count - 1));
    int16_t x1 = plotX + (int16_t)lroundf((float)(i + 1) * (plotW - 1) / (float)(ser.count - 1));
    int16_t y0 = plotY + plotH - 2 - (int16_t)lroundf(((ser.pts[i] - minV) / span) * (plotH - 4));
    int16_t y1 = plotY + plotH - 2 - (int16_t)lroundf(((ser.pts[i + 1] - minV) / span) * (plotH - 4));

    int16_t segDx = max(1, (int)(x1 - x0));
    for (int16_t sx = x0; sx <= x1; sx++) {
      int16_t sy = y0 + (int16_t)lroundf((float)(y1 - y0) * (float)(sx - x0) / (float)segDx);
      if (botAxisY > sy + 1) {
        dst.drawFastVLine(sx, sy + 1, botAxisY - sy - 1, fillCol);
      }
    }

    dst.drawLine(x0, y0, x1, y1, lineCol);
    dst.drawLine(x0, y0 + 1, x1, y1 + 1, lineCol);
  }

  int16_t lastX = plotX + plotW - 1;
  int16_t lastY = plotY + plotH - 2 - (int16_t)lroundf(((ser.pts[ser.count - 1] - minV) / span) * (plotH - 4));
  dst.fillCircle(lastX, lastY, 3, lineCol);
}

static int sSelectedStock = -1;

static void renderMarketsGrid()
{
  tft.fillScreen(0x0841);

  // Header bar in original NotoSansBold24Full font size
  tft.fillRect(0, 0, 800, 54, 0x10A2);
  tft.drawFastHLine(0, 54, 800, 0x31A6);
  tft.loadFont(NotoSansBold24Full);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(0xFFFF, 0x10A2);
  tft.drawString("Markets", 20, 27);

  if (sFxValid && sGbpUsd > 0.1f) {
    char fxBuf[32];
    snprintf(fxBuf, sizeof(fxBuf), "GBP/USD %.4f", sGbpUsd);
    tft.setTextDatum(MR_DATUM);
    tft.setTextColor(0x67E0, 0x10A2);
    tft.drawString(fxBuf, 780, 27);
  }
  tft.unloadFont();

  const int16_t startX = 18;
  const int16_t startY = 64;
  const int16_t cardW = 376;
  const int16_t cardH = 112;
  const int16_t gapX = 12;
  const int16_t gapY = 9;

  int tf = sTimeframeIdx;
  if (tf < 0 || tf >= NUM_TIMEFRAMES) tf = 0;

  for (int i = 0; i < 6; i++) {
    int col = i % 2;
    int row = i / 2;
    int16_t cx = startX + col * (cardW + gapX);
    int16_t cy = startY + row * (cardH + gapY);

    tft.fillRoundRect(cx, cy, cardW, cardH, 12, 0x18E3);
    tft.drawRoundRect(cx, cy, cardW, cardH, 12, 0x31A6);

    if (i >= sQuoteCount || !sQuotes[i].valid) {
      if (i < sQuoteCount && sQuotes[i].symbol[0] != '\0') {
        tft.setTextDatum(TL_DATUM);
        tft.setTextColor(0xDEFB, 0x18E3);
        tft.loadFont(NotoSansBold24Full);
        tft.drawString(sQuotes[i].symbol, cx + 14, cy + 12);
        tft.unloadFont();
        tft.setTextFont(2);
        tft.setTextColor(0x9CD3, 0x18E3);
        tft.drawString("Loading...", cx + 14, cy + 48);
      }
      continue;
    }

    const StockQuote &q = sQuotes[i];
    const float *pts = q.series[tf].pts;
    int ptCnt = q.series[tf].count;

    float endPrice = (ptCnt > 0 && pts[ptCnt - 1] > 0.0f) ? pts[ptCnt - 1] : q.price;
    if (tf == 0 && q.price > 0.0f) endPrice = q.price;

    float refPrice = q.prevClose;
    if (tf > 0 && ptCnt > 0 && pts[0] > 0.0f) {
      refPrice = pts[0];
    } else if ((refPrice <= 0.0f) && ptCnt > 1 && pts[0] > 0.0f) {
      refPrice = pts[0];
    }

    float valChg = (refPrice > 0.0f) ? (endPrice - refPrice) : 0.0f;
    float pct = (refPrice > 0.0f) ? ((valChg / refPrice) * 100.0f) : 0.0f;
    bool isUp = (valChg >= 0.0f);
    uint16_t chgCol = isUp ? 0x2F6B : 0xF986;

    const int16_t gW = 122;
    const int16_t gH = 76;
    const int16_t gX = cx + cardW - gW - 12;
    const int16_t gY = cy + 18;

    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0xFFFF, 0x18E3);
    tft.loadFont(NotoSansBold24Full);
    tft.drawString(q.symbol, cx + 14, cy + 10);
    int16_t symW = tft.textWidth(q.symbol);
    tft.unloadFont();

    tft.setTextFont(2);
    tft.setTextColor(0x9CD3, 0x18E3);
    int16_t nameX = cx + 14 + symW + 8;
    int16_t maxNameW = (gX - 8) - nameX;
    if (maxNameW > 24) {
      String shortName = q.name;
      shortName.replace(" Corporation", "");
      shortName.replace(", Inc.", "");
      shortName.replace(" Inc.", "");
      shortName.replace(" Group plc", "");
      shortName.replace(" plc", "");
      while (shortName.length() > 3 && tft.textWidth(shortName) > maxNameW) {
        shortName.remove(shortName.length() - 1);
      }
      tft.drawString(shortName, nameX, cy + 15);
    }

    char priceBuf[24];
    if (q.isPence) {
      snprintf(priceBuf, sizeof(priceBuf), "%.1fp", endPrice);
    } else {
      snprintf(priceBuf, sizeof(priceBuf), "USD %.2f", endPrice);
    }
    tft.loadFont(NotoSansBold24Full);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0xFFFF, 0x18E3);
    tft.drawString(priceBuf, cx + 14, cy + 44);

    char metricBuf[28];
    if (sMetricMode == 0) {
      snprintf(metricBuf, sizeof(metricBuf), "%s%.2f%%", isUp ? "+" : "", pct);
    } else if (sMetricMode == 1) {
      if (q.isPence) {
        snprintf(metricBuf, sizeof(metricBuf), "%s%.1fp", isUp ? "+" : "", valChg);
      } else {
        snprintf(metricBuf, sizeof(metricBuf), "%s%.2f", isUp ? "+" : "", valChg);
      }
    } else {
      if (q.isPence) {
        snprintf(metricBuf, sizeof(metricBuf), "%.0f-%.0fp", q.dayLow, q.dayHigh);
      } else {
        snprintf(metricBuf, sizeof(metricBuf), "%.1f-%.1f", q.dayLow, q.dayHigh);
      }
    }
    tft.setTextColor(chgCol, 0x18E3);
    tft.drawString(metricBuf, cx + 14, cy + 76);
    tft.unloadFont();

    // Apple Stocks-style sparkline
    tft.drawFastVLine(gX, gY, gH, 0x6B6D);
    tft.drawFastHLine(gX, gY + gH, gW, 0x6B6D);
    tft.drawFastHLine(gX + 1, gY + (gH / 2), gW - 1, 0x2965);

    if (ptCnt >= 2) {
      float minV = pts[0], maxV = pts[0];
      for (int k = 1; k < ptCnt; k++) {
        if (pts[k] < minV) minV = pts[k];
        if (pts[k] > maxV) maxV = pts[k];
      }
      if (refPrice > 0.0f) {
        if (refPrice < minV) minV = refPrice;
        if (refPrice > maxV) maxV = refPrice;
      }
      float span = maxV - minV;
      if (span < 0.0001f) span = 1.0f;

      int16_t baseY = gY + gH - 4 - (int16_t)(((refPrice - minV) / span) * (gH - 8));
      if (baseY < gY + 2) baseY = gY + 2;
      if (baseY > gY + gH - 2) baseY = gY + gH - 2;
      for (int16_t dx = gX + 2; dx < gX + gW - 2; dx += 4) {
        tft.drawPixel(dx, baseY, 0x8C71);
      }

      uint16_t fillCol = isUp ? 0x0B24 : 0x4082;
      int16_t prevX = gX + 2;
      int16_t prevY = gY + gH - 4 - (int16_t)(((pts[0] - minV) / span) * (gH - 8));
      for (int k = 1; k < ptCnt; k++) {
        int16_t px = gX + 2 + (int16_t)((k * (gW - 5)) / (ptCnt - 1));
        int16_t py = gY + gH - 4 - (int16_t)(((pts[k] - minV) / span) * (gH - 8));
        if (py < gY + 2) py = gY + 2;
        if (py > gY + gH - 2) py = gY + gH - 2;
        int16_t topFill = (py < baseY) ? py : baseY;
        int16_t botFill = (py > baseY) ? py : baseY;
        if (botFill > topFill) {
          tft.drawFastVLine(px, topFill, botFill - topFill, fillCol);
        }
        tft.drawLine(prevX, prevY, px, py, chgCol);
        prevX = px;
        prevY = py;
      }
      tft.fillCircle(prevX, prevY, 2, chgCol);
    }
  }

  // Bottom 4-button bar in original NotoSansBold24Full font size:
  // [Timeframe] [Metric (% Chg / Val Chg / Range)] [Refresh] [Back]
  const char *tfLabels[6] = { "Daily", "Weekly", "Monthly", "YTD", "1Yr", "5Yr" };
  const char *metricLabels[3] = { "% Chg", "Val Chg", "Range" };
  int mIdx = sMetricMode;
  if (mIdx < 0 || mIdx > 2) mIdx = 0;

  const int16_t btnY = 424;
  const int16_t btnH = 46;
  const int16_t btnW = 182;
  const int16_t btnGap = 12;
  const int16_t b0X = 18;
  const int16_t b1X = b0X + btnW + btnGap;
  const int16_t b2X = b1X + btnW + btnGap;
  const int16_t b3X = b2X + btnW + btnGap;

  tft.loadFont(NotoSansBold24Full);
  tft.setTextDatum(MC_DATUM);

  // Button 1: Timeframe (Daily / Weekly / Monthly / YTD / 1Yr / 5Yr)
  tft.fillRoundRect(b0X, btnY, btnW, btnH, 10, 0x2145);
  tft.drawRoundRect(b0X, btnY, btnW, btnH, 10, 0x07FF);
  tft.setTextColor(0x07FF, 0x2145);
  tft.drawString(tfLabels[tf], b0X + btnW / 2, btnY + btnH / 2);

  // Button 2: Metric (% Chg / Val Chg / Range)
  tft.fillRoundRect(b1X, btnY, btnW, btnH, 10, 0x2145);
  tft.drawRoundRect(b1X, btnY, btnW, btnH, 10, 0x5AEB);
  tft.setTextColor(0xFFFF, 0x2145);
  tft.drawString(metricLabels[mIdx], b1X + btnW / 2, btnY + btnH / 2);

  // Button 3: Refresh
  tft.fillRoundRect(b2X, btnY, btnW, btnH, 10, 0x18E3);
  tft.drawRoundRect(b2X, btnY, btnW, btnH, 10, 0x4A69);
  tft.setTextColor(0xDEFB, 0x18E3);
  tft.drawString("Refresh", b2X + btnW / 2, btnY + btnH / 2);

  // Button 4: Back
  tft.fillRoundRect(b3X, btnY, btnW, btnH, 10, 0x3104);
  tft.drawRoundRect(b3X, btnY, btnW, btnH, 10, 0x9CD3);
  tft.setTextColor(0xFFFF, 0x3104);
  tft.drawString("Back", b3X + btnW / 2, btnY + btnH / 2);

  tft.unloadFont();

  // Detail modal overlay if a stock card is open
  if (sSelectedStock >= 0 && sSelectedStock < 6 && sQuotes[sSelectedStock].valid) {
    const StockQuote &sq = sQuotes[sSelectedStock];
    const int16_t mw = 520, mh = 290;
    const int16_t mx = (800 - mw) / 2, my = (480 - mh) / 2;
    tft.fillRoundRect(mx, my, mw, mh, 16, 0x10A2);
    tft.drawRoundRect(mx, my, mw, mh, 16, 0x07FF);

    tft.loadFont(NotoSansBold24Full);
    tft.setTextDatum(TL_DATUM);
    tft.setTextColor(0xFFFF, 0x10A2);
    tft.drawString(sq.symbol, mx + 24, my + 20);
    tft.setTextColor(0x07FF, 0x10A2);
    tft.drawString(sq.name, mx + 24, my + 52);

    char l1[48], l2[48], l3[48], l4[48];
    if (sq.isPence) {
      snprintf(l1, sizeof(l1), "Last: %.1fp   Prev: %.1fp", sq.price, sq.prevClose);
      snprintf(l2, sizeof(l2), "Day Range: %.1fp - %.1fp", sq.dayLow, sq.dayHigh);
      snprintf(l3, sizeof(l3), "52W Range: %.1fp - %.1fp", sq.fiftyTwoWkLow, sq.fiftyTwoWkHigh);
      snprintf(l4, sizeof(l4), "Day Chg: %+.1fp (%+.2f%%)", sq.price - sq.prevClose,
               sq.prevClose > 0 ? ((sq.price - sq.prevClose) / sq.prevClose) * 100.0f : 0.0f);
    } else {
      snprintf(l1, sizeof(l1), "Last: USD %.2f   Prev: %.2f", sq.price, sq.prevClose);
      snprintf(l2, sizeof(l2), "Day Range: %.2f - %.2f", sq.dayLow, sq.dayHigh);
      snprintf(l3, sizeof(l3), "52W Range: %.2f - %.2f", sq.fiftyTwoWkLow, sq.fiftyTwoWkHigh);
      snprintf(l4, sizeof(l4), "Day Chg: %+.2f (%+.2f%%)", sq.price - sq.prevClose,
               sq.prevClose > 0 ? ((sq.price - sq.prevClose) / sq.prevClose) * 100.0f : 0.0f);
    }
    tft.setTextColor(0xDEFB, 0x10A2);
    tft.drawString(l1, mx + 24, my + 98);
    tft.drawString(l2, mx + 24, my + 134);
    tft.drawString(l3, mx + 24, my + 170);
    tft.drawString(l4, mx + 24, my + 206);

    tft.setTextDatum(MC_DATUM);
    tft.setTextColor(0x9CD3, 0x10A2);
    tft.drawString("Tap anywhere to close", mx + mw / 2, my + mh - 24);
    tft.unloadFont();
  }
}

static void showStockDetailModal(const StockQuote &q) {
  int16_t mw = 540, mh = 286;
  int16_t mx = (DISP_W - mw) / 2, my = (DISP_H - mh) / 2;
  tft.fillRoundRect(mx, my, mw, mh, 14, UI_CARD_ALT);
  tft.drawRoundRect(mx, my, mw, mh, 14, UI_ACCENT);

  tft.loadFont(NotoSansBold24Full);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, UI_CARD_ALT);
  tft.drawString(String(q.symbol) + " - " + String(q.name), mx + 22, my + 18);

  char l1[48], l2[48], l3[48], l4[48];
  float diff = q.price - q.prevClose;
  float pct = (q.prevClose > 0.0f) ? ((diff / q.prevClose) * 100.0f) : 0.0f;
  if (q.isPence) {
    snprintf(l1, sizeof(l1), "Last: %.1fp   Prev: %.1fp", q.price, q.prevClose);
    snprintf(l2, sizeof(l2), "Day: %.1fp - %.1fp", q.dayLow, q.dayHigh);
    snprintf(l3, sizeof(l3), "52W: %.1fp - %.1fp", q.fiftyTwoWkLow, q.fiftyTwoWkHigh);
    snprintf(l4, sizeof(l4), "Day Chg: %s%.1fp (%s%.2f%%)", diff >= 0 ? "+" : "", diff, pct >= 0 ? "+" : "", pct);
  } else {
    snprintf(l1, sizeof(l1), "Last: %s %.2f   Prev: %.2f", q.currency, q.price, q.prevClose);
    snprintf(l2, sizeof(l2), "Day: %.2f - %.2f", q.dayLow, q.dayHigh);
    snprintf(l3, sizeof(l3), "52W: %.2f - %.2f", q.fiftyTwoWkLow, q.fiftyTwoWkHigh);
    snprintf(l4, sizeof(l4), "Day Chg: %s%.2f (%s%.2f%%)", diff >= 0 ? "+" : "", diff, pct >= 0 ? "+" : "", pct);
  }

  tft.setTextColor(UI_TEXT_MUTED, UI_CARD_ALT);
  tft.drawString(l1, mx + 22, my + 64);
  tft.drawString(l2, mx + 22, my + 100);
  tft.drawString(l3, mx + 22, my + 136);
  tft.setTextColor(pct >= 0.0f ? UI_SUCCESS : UI_DANGER, UI_CARD_ALT);
  tft.drawString(l4, mx + 22, my + 172);

  int16_t cw = 160, ch = 42, cx = mx + (mw - cw) / 2, cy = my + mh - 56;
  tft.fillRoundRect(cx, cy, cw, ch, 10, UI_ACCENT_DK);
  tft.drawRoundRect(cx, cy, cw, ch, 10, UI_ACCENT);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_WHITE, UI_ACCENT_DK);
  tft.drawString("Close", cx + cw / 2, cy + ch / 2 + 1);
  tft.unloadFont();
  tft.setTextDatum(TL_DATUM);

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
    sTimeframeIdx = 0;
    sTimeframeIdx = 0;
  loadMarketsConfig();
  sTimeframeIdx = 0;
  gAbortActiveSubScreen = false;
  sRequestedTf = sTimeframeIdx;
  startMarketsBgTaskIfNeeded();
  renderMarketsGrid();

  uint16_t tx = 0, ty = 0;
  bool wasTouching = true;
  unsigned long lastAutoTickMs = millis();

  while (!gAbortActiveSubScreen) {
    otaServer.handleClient();
    LcarsAudio::update();

    if (sNeedsRedraw) {
      sNeedsRedraw = false;
      renderMarketsGrid();
    }

    // Trigger silent background refresh every 5 minutes without blocking UI
    if (millis() - lastAutoTickMs >= 300000UL) {
      lastAutoTickMs = millis();
      sRequestedTf = sTimeframeIdx;
    }

    bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching) {
      lastBacklightBoostMs = millis();
      int16_t footY = DISP_H - 56;
      int16_t gapB = 12;
      int16_t btnW = (DISP_W - 36 - (gapB * 3)) / 4;

      if (ty >= footY && ty <= footY + 46) {
        if (tx >= 18 && tx <= 18 + btnW) {
          LcarsAudio::beepHigh();
          sTimeframeIdx = (sTimeframeIdx + 1) % NUM_TIMEFRAMES;
          sRequestedTf = sTimeframeIdx;
          renderMarketsGrid();
        } else if (tx >= 18 + (btnW + gapB) && tx <= 18 + (btnW + gapB) + btnW) {
          LcarsAudio::beepHigh();
          sMetricMode = (sMetricMode + 1) % 3;
          renderMarketsGrid();
        } else if (tx >= 18 + (btnW + gapB) * 2 && tx <= 18 + (btnW + gapB) * 2 + btnW) {
          LcarsAudio::beepHigh();
          taskENTER_CRITICAL(&sMarketsMux);
          if (sQuotes) {
            for (int i = 0; i < 6; i++) sQuotes[i].series[sTimeframeIdx].fetchedMs = 0;
          }
          sLastFxFetchMs = 0;
          taskEXIT_CRITICAL(&sMarketsMux);
          sRequestedTf = sTimeframeIdx;
        } else if (tx >= 18 + (btnW + gapB) * 3) {
          LcarsAudio::beepLow();
          break;
        }
      } else if (ty >= 56 && ty <= 410) {
        int colIdx = (tx < DISP_W / 2) ? 0 : 1;
        int rowIdx = (ty - 56) / 120;
        int idx = rowIdx * 2 + colIdx;
        StockQuote qSnap;
        bool canOpen = false;
        taskENTER_CRITICAL(&sMarketsMux);
        if (sQuotes && idx >= 0 && idx < sQuoteCount && sQuotes[idx].valid) {
          qSnap = sQuotes[idx];
          canOpen = true;
        }
        taskEXIT_CRITICAL(&sMarketsMux);
        if (canOpen) {
          LcarsAudio::beepHigh();
          showStockDetailModal(qSnap);
          renderMarketsGrid();
        }
      }
    }
    wasTouching = touching;
    delay(16);
  }
}
#endif