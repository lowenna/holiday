#include "markets.h"
// ============================================================================
// ui_waveshare.cpp - Dedicated 800x480 PSRAM-Composited UI for Waveshare 4.3B/4.3C
// Uses an atomic 800x480 16-bit PSRAM back-buffer (768 KB) for tear-free,
// flicker-free 60 fps transitions and true frosted glass translucency.
// ============================================================================
#ifdef BOARD_WAVESHARE_43C
#include "display_config.h"
#include "holiday_ui.h"
#include "ui_widgets.h"
#include "nvs_config.h"
#include "touch_backlight.h"
#include "boot_wifi.h"
#include "audio.h"
#include "iss.h"
#include "planets.h"
#include "f1.h"
#include "fw_version.h"
#include "maldives.h"
#include "NotoSansBold36.h"
#include "NotoSansBold48Digits.h"
#ifdef BOARD_WAVESHARE_43C

bool gWsDockAnimating = false;

static float sWsDockAnimFrom = 0.0f;
static float sWsDockAnimTo = 0.0f;

float gWsDockAnim = 0.0f;
static uint32_t sWsDockAnimStartMs = 0;

void startWaveshareDockAnim(bool show)
{
    float target = show ? 1.0f : 0.0f;
    if (fabsf(gWsDockAnim - target) < 0.01f && !gWsDockAnimating) {
        gWsDockAnim = target;
        return;
    }
    sWsDockAnimFrom = gWsDockAnim;
    sWsDockAnimTo = target;
    sWsDockAnimStartMs = millis();
    gWsDockAnimating = true;
}

bool stepWaveshareDockAnim()
{
    if (!gWsDockAnimating) return false;
    uint32_t elapsed = millis() - sWsDockAnimStartMs;
    const uint32_t dur = 220;
    if (elapsed >= dur) {
        gWsDockAnim = sWsDockAnimTo;
        gWsDockAnimating = false;
        return true;
    }
    float t = (float)elapsed / (float)dur;
    float ease = 1.0f - powf(1.0f - t, 3.0f);
    gWsDockAnim = sWsDockAnimFrom + (sWsDockAnimTo - sWsDockAnimFrom) * ease;
    return true;
}

#endif
#ifdef BOARD_WAVESHARE_43C
#include "NotoSansBold88Digits.h"
#include "NotoSansBold24Full.h"
#endif
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <LittleFS.h>
#ifndef BOARD_WAVESHARE_43C
#include <TJpg_Decoder.h>
#endif

extern TFT_eSPI tft;
extern WebServer otaServer;
extern Preferences prefs;
extern TFT_eSprite topTimeSprite;
extern TFT_eSprite countdownFgSprite;

extern char gHour[3], gMins[3], gDay[3], gMonth[3], gYear[5];
extern char gWhere[21], gHomeWhere[21];
extern bool gSoundEnabled, gWeatherEnabled, gDimmerEnabled, gIslandPlusOne, gRainAsPercent;
extern time_t rawhol;
extern char otaHostname[24];
extern uint32_t gMaxLoopMs;

extern uint16_t gClockColor565;
extern bool gClockColorIsBright;
extern bool gHasValidFlashBg;
extern long getEffectiveDestOffsetSec();
extern void playBeep(uint16_t freq, uint16_t durMs);

extern portMUX_TYPE gWeatherMux;
extern String weatherTempStr, weatherCondStr;
extern bool weatherGeoFailed, homeGeoFailed, hasDestUtcOffset;
extern bool isForecastPillVisible;
extern void hideForecastPill();
extern int16_t WHERE_Y;

constexpr int16_t SCREEN_W = DISP_W;
constexpr int16_t SCREEN_H = DISP_H;
constexpr int16_t TOP_BAR_H = (DISP_W >= 600) ? 44 : 24;

int countdownClockMode = 0;
bool isClockModePillVisible = false;
unsigned long clockModePillShownMs = 0;

static TFT_eSprite *gSliceSpritePtr = nullptr;

static int16_t gSliceMaxH = 0;

// TJpgDec callback for full-screen background rendering
static bool tftOutputMainBg(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= SCREEN_H) return false;
#if defined(BOARD_WAVESHARE_43C)
  if (DISP_W >= 600) {
    int16_t dx0=(x*DISP_W)/320,dx1=((x+w)*DISP_W)/320,dy0=(y*DISP_H)/240,dy1=((y+h)*DISP_H)/240;
    int16_t dw=dx1-dx0,dh=dy1-dy0;
    for(int16_t py=0;py<dh;py++){const uint16_t *sr=bitmap+((py*h)/dh)*w;for(int16_t px=0;px<dw;px++)tft.drawPixel(dx0+px,dy0+py,sr[(px*w)/dw]);}
  } else
#endif
  tft.pushImage(x, y, w, h, bitmap);
  return true;
}

static bool tftOutputBgSlice(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t *bitmap)
{
  if (y >= gSliceMaxH || gSliceSpritePtr == nullptr) return false;
  gSliceSpritePtr->pushImage(x, y, w, h, bitmap);
  return true;
}

void drawStaticBackgroundImage()
{
#ifdef BOARD_WAVESHARE_43C
  TJpgDec.setTargetSprite(nullptr);
#endif
  TJpgDec.setCallback(tftOutputMainBg);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg")) TJpgDec.drawFsJpg(0, 0, "/bg.jpg", LittleFS);
  else TJpgDec.drawJpg(0, 0, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
}

void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t screenY, int16_t sliceH)
{
#ifdef BOARD_WAVESHARE_43C
  static lgfx::LGFX_Sprite *sBgSpr = nullptr;
  static bool sFl = false, sOk = false;
  static size_t sLastBgSz = 0;
  static time_t sLastBgTime = 0;
  bool wf = (gHasValidFlashBg && LittleFS.exists("/bg.jpg"));
  size_t curBgSz = 0;
  time_t curBgTime = 0;
  if (wf) {
    File bf = LittleFS.open("/bg.jpg", "r");
    if (bf) { curBgSz = bf.size(); curBgTime = bf.getLastWrite(); bf.close(); }
  }
  if (!sBgSpr) { sBgSpr = new lgfx::LGFX_Sprite(&tft); sBgSpr->setPsram(true); sBgSpr->setColorDepth(16); sBgSpr->createSprite(SCREEN_W, SCREEN_H); }
  if (sBgSpr && sBgSpr->width() == SCREEN_W && sBgSpr->height() == SCREEN_H) {
    if (!sOk || sFl != wf || (wf && (curBgSz != sLastBgSz || curBgTime != sLastBgTime))) {
      sBgSpr->fillSprite(TFT_BLACK);
      if (wf) { TJpgDec.setTargetSprite(sBgSpr); TJpgDec.drawFsJpg(0, 0, "/bg.jpg", LittleFS); TJpgDec.setTargetSprite(nullptr); }
      else { TJpgDec.setTargetSprite(sBgSpr); TJpgDec.drawJpg(0, 0, maldives__esp32__jpg, sizeof(maldives__esp32__jpg)); TJpgDec.setTargetSprite(nullptr); }
      sFl = wf; sLastBgSz = curBgSz; sLastBgTime = curBgTime; sOk = true;
    }
    spr.fillSprite(TFT_BLACK);
    sBgSpr->pushSprite(&spr, 0, -screenY);
    return;
  }
#endif
  spr.setSwapBytes(true); spr.fillSprite(TFT_BLACK); gSliceSpritePtr = &spr; gSliceMaxH = sliceH;
  TJpgDec.setCallback(tftOutputBgSlice);
  if (gHasValidFlashBg && LittleFS.exists("/bg.jpg")) TJpgDec.drawFsJpg(0, -screenY, "/bg.jpg", LittleFS);
  else TJpgDec.drawJpg(0, -screenY, maldives__esp32__jpg, sizeof(maldives__esp32__jpg));
  gSliceSpritePtr = nullptr; spr.setSwapBytes(false);
}
void sendBuiltinBgJpg(WebServer &srv){srv.send_P(200,"image/jpeg",(const char*)maldives__esp32__jpg,sizeof(maldives__esp32__jpg));}
void initSprites(){topTimeSprite.deleteSprite();topTimeSprite.setColorDepth(16); topTimeSprite.createSprite(SCREEN_W,TOP_BAR_H);topTimeSprite.setSwapBytes(true);countdownFgSprite.deleteSprite();countdownFgSprite.setColorDepth(16); countdownFgSprite.createSprite(SCREEN_W,(DISP_W>=600)?108:32);countdownFgSprite.setSwapBytes(true);}
void drawWifiSignalBars(int x,int y){int32_t r=WiFi.RSSI();int b=(WiFi.status()==WL_CONNECTED)?((r>=-55)?4:((r>=-67)?3:((r>=-78)?2:1))):0;uint16_t c=(b>=3)?TFT_GREEN:((b==2)?TFT_YELLOW:TFT_RED);for(int i=0;i<4;i++){int bh=3+i*3,bx=x+i*4,by=y+13-bh;topTimeSprite.fillRect(bx,by,3,bh,(i<b)?c:tft.alphaBlend(110,TFT_LIGHTGREY,topTimeSprite.readPixel(bx+1,by+bh/2)));}}
void drawSettingsGearIcon(TFT_eSprite &spr,int cx,int cy,uint16_t col){uint16_t bg=spr.readPixel(cx,cy);for(int i=0;i<8;i++){float a=i*0.7854f;spr.fillRoundRect(cx+(int)roundf(cosf(a)*7.2f)-1,cy+(int)roundf(sinf(a)*7.2f)-1,3,3,1,col);}spr.fillCircle(cx,cy,6,col);spr.fillCircle(cx,cy,2,bg);spr.drawCircle(cx,cy,3,0x7BEF);}
void displayCurrentTimeSprite(time_t rawLocal){
  if (topTimeSprite.width() != SCREEN_W || topTimeSprite.height() != TOP_BAR_H) {
    topTimeSprite.deleteSprite();
    topTimeSprite.setColorDepth(16);
    topTimeSprite.setColorDepth(16); if (topTimeSprite.createSprite(SCREEN_W, TOP_BAR_H) == nullptr) return;
    topTimeSprite.setSwapBytes(true);
  }
  fillSpriteWithMaldivesSlice(topTimeSprite,0,TOP_BAR_H);
  for(int16_t y=0;y<TOP_BAR_H-1;y++)for(int16_t x=0;x<SCREEN_W;x++)topTimeSprite.drawPixel(x,y,tft.alphaBlend(165,0x0008,topTimeSprite.readPixel(x,y)));
  topTimeSprite.drawFastHLine(0, TOP_BAR_H - 1, SCREEN_W, 0x0451);
  const int16_t midY=TOP_BAR_H/2;
#ifdef BOARD_WAVESHARE_43C
  if (SCREEN_W >= 600) {
    int32_t r = WiFi.RSSI();
    int b = (WiFi.status() == WL_CONNECTED) ? ((r >= -55) ? 4 : ((r >= -67) ? 3 : ((r >= -78) ? 2 : 1))) : 0;
    uint16_t c = (b >= 3) ? 0x072E : ((b == 2) ? TFT_YELLOW : TFT_RED);
    for (int i = 0; i < 4; i++) {
      int bh = 6 + i * 5, bx = 14 + i * 8, by = midY + 11 - bh;
      topTimeSprite.fillRect(bx, by, 5, bh, (i < b) ? c : 0x4208);
    }
    topTimeSprite.loadFont(NotoSansBold24Full);
    topTimeSprite.setTextDatum(ML_DATUM);
    const int16_t textY = midY - 2;
    int x = 56, mx = SCREEN_W - 54;
    time_t _nowUtcTop = time(nullptr);
    time_t _depUtcTop = getDepartureUtcEpoch();
    if (_nowUtcTop > 1700000000L && getHolidayState(_nowUtcTop) == HOLIDAY_ACTIVE && _depUtcTop > 0 && difftime(_nowUtcTop, _depUtcTop) >= 0) {
      String d = "Day " + String(((int)difftime(_nowUtcTop, _depUtcTop) / 86400) + 1);
      topTimeSprite.setTextColor(TFT_GOLD);
      topTimeSprite.drawString(d, x, textY);
      x += topTimeSprite.textWidth(d) + 14;
    }
    String st, sc;
    taskENTER_CRITICAL(&gWeatherMux);
    st = weatherTempStr;
    sc = weatherCondStr;
    taskEXIT_CRITICAL(&gWeatherMux);
    topTimeSprite.setTextColor(TFT_WHITE);
    if ((weatherGeoFailed || homeGeoFailed) && x < mx) {
      topTimeSprite.setTextColor(TFT_ORANGE);
      topTimeSprite.drawString(weatherGeoFailed ? "Destination not found" : "Home not found", x, textY);
    } else if (gWeatherEnabled && st.length() > 0 && x < mx) {
      topTimeSprite.drawString(st, x, textY);
      int tw = topTimeSprite.textWidth(st);
      topTimeSprite.drawCircle(x + tw + 4, textY - 6, 3, TFT_WHITE);
      topTimeSprite.drawCircle(x + tw + 4, textY - 6, 2, TFT_WHITE);
      String sf = "C " + (sc.startsWith("C ") ? sc.substring(2) : sc);
      while (sf.length() > 0 && (x + tw + 11 + topTimeSprite.textWidth(sf)) > mx) sf.remove(sf.length() - 1);
      if (sf.length() > 0) topTimeSprite.drawString(sf, x + tw + 11, textY);
    } else if (x < mx) {
      String ss = WiFi.SSID();
      while (ss.length() > 0 && (x + topTimeSprite.textWidth(ss)) > mx) ss.remove(ss.length() - 1);
      topTimeSprite.drawString(ss, x, textY);
    }
    topTimeSprite.unloadFont();
    topTimeSprite.setTextDatum(TL_DATUM);
    topTimeSprite.pushSprite(0, 0);
    return;
  }
#endif
  drawWifiSignalBars(5,midY-7);
  topTimeSprite.setFreeFont(nullptr);topTimeSprite.setTextFont(2);topTimeSprite.setTextSize(1);topTimeSprite.setTextDatum(ML_DATUM);
  int x=27,mx=SCREEN_W-26;
  time_t _nowUtcTop = time(nullptr);
  time_t _depUtcTop = getDepartureUtcEpoch();
  if(_nowUtcTop>1700000000L&&getHolidayState(_nowUtcTop)==HOLIDAY_ACTIVE&&_depUtcTop>0&&difftime(_nowUtcTop,_depUtcTop)>=0){String d="Day "+String(((int)difftime(_nowUtcTop,_depUtcTop)/86400)+1);topTimeSprite.setTextColor(TFT_GOLD);topTimeSprite.drawString(d,x,midY,2);x+=topTimeSprite.textWidth(d,2)+8;}
  String st,sc;taskENTER_CRITICAL(&gWeatherMux);st=weatherTempStr;sc=weatherCondStr;taskEXIT_CRITICAL(&gWeatherMux);topTimeSprite.setTextColor(TFT_WHITE);
  if((weatherGeoFailed||homeGeoFailed)&&x<mx){topTimeSprite.setTextColor(TFT_ORANGE);topTimeSprite.drawString(weatherGeoFailed?"Destination not found":"Home not found",x,midY,2);}
  else if(gWeatherEnabled&&st.length()>0&&x<mx){topTimeSprite.drawString(st,x,midY,2);int tw=topTimeSprite.textWidth(st,2);topTimeSprite.drawCircle(x+tw+2,midY-4,2,TFT_WHITE);String sf="C "+(sc.startsWith("C ")?sc.substring(2):sc);while(sf.length()>0&&(x+tw+6+topTimeSprite.textWidth(sf,2))>mx)sf.remove(sf.length()-1);if(sf.length()>0)topTimeSprite.drawString(sf,x+tw+6,midY,2);}
  else if(x<mx){String ss=WiFi.SSID();while(ss.length()>0&&(x+topTimeSprite.textWidth(ss,2))>mx)ss.remove(ss.length()-1);topTimeSprite.drawString(ss,x,midY,2);}
  topTimeSprite.setTextDatum(TL_DATUM);drawSettingsGearIcon(topTimeSprite,SCREEN_W-13,midY,TFT_WHITE);topTimeSprite.pushSprite(0,0);
}
void displaySSIDAndWhen(){displayCurrentTimeSprite(time(nullptr));}
int16_t wsLerpY(int16_t yClosed, int16_t yOpen);
void drawWhere(bool isArrived){
  HolidayState _hs = getHolidayState(time(nullptr)); String labelText=String((_hs == HOLIDAY_ENDED && strlen(gHomeWhere) > 0 ? gHomeWhere : gWhere)); String subPillText="";
  if(gF1ModeEnabled){F1SessionInfo ns={};String gp,loc;int r=0,sn=2026;if(getNextF1Session(ns,gp,loc,r,sn)){labelText=loc.length()>0?loc:gp;subPillText="Next: "+String(ns.fullName);}else{labelText="Formula 1";subPillText=f1FetchInProgress?"Syncing schedule...":"Waiting for F1 data";}}
  if(labelText.length()==0)labelText="Holiday";
  if(DISP_W>=600){
    const int16_t boxY = wsLerpY(TOP_BAR_H + 8, TOP_BAR_H + 2);
    const int16_t boxH = 88;
    if(countdownFgSprite.width()!=SCREEN_W||countdownFgSprite.height()<boxH){countdownFgSprite.deleteSprite();countdownFgSprite.setColorDepth(16);if(countdownFgSprite.createSprite(SCREEN_W,112)==nullptr)return;}
    fillSpriteWithMaldivesSlice(countdownFgSprite,boxY,boxH);
    countdownFgSprite.loadFont(NotoSansBold36);
    countdownFgSprite.setTextSize(2);
    if(countdownFgSprite.textWidth(labelText) > (SCREEN_W - 40)) countdownFgSprite.setTextSize(1);
    countdownFgSprite.setTextDatum(MC_DATUM);
    int16_t cx = SCREEN_W / 2, cy = (boxH / 2) - 1;
    countdownFgSprite.setTextColor(0x0008);
    countdownFgSprite.drawString(labelText,cx+3,cy+3);
    countdownFgSprite.drawString(labelText,cx+2,cy+2);
    countdownFgSprite.setTextColor(gF1ModeEnabled?TFT_WHITE:(isArrived?TFT_GOLD:TFT_WHITE));
    countdownFgSprite.drawString(labelText,cx,cy);
    countdownFgSprite.setTextSize(1);
    countdownFgSprite.unloadFont();
    countdownFgSprite.setTextDatum(TL_DATUM);
    countdownFgSprite.pushSprite(0,boxY,0,0,SCREEN_W,boxH);
    if(gF1ModeEnabled&&subPillText.length()>0){tft.setFreeFont(nullptr);tft.setTextFont(2);int16_t pw=tft.textWidth(subPillText,2)+18; int16_t ph=22; int16_t px=(SCREEN_W-pw)/2; int16_t py=boxY+boxH+4;tft.fillRoundRect(px,py,pw,ph,11,0x3000);tft.drawRoundRect(px,py,pw,ph,11,UI_DANGER);tft.setTextDatum(MC_DATUM);tft.setTextColor(TFT_WHITE,0x3000);tft.drawString(subPillText,SCREEN_W/2,py+(ph/2),2);tft.setTextDatum(TL_DATUM);}
    return;
  }
  tft.loadFont(NotoSansBold36);bool useSmooth=(tft.textWidth(labelText)<=308);int16_t fontH=useSmooth?tft.fontHeight():26;
  if(!useSmooth){tft.unloadFont();tft.setFreeFont(&FreeSansBold12pt7b);tft.setTextSize(1);}
  int16_t boxY=constrain((int16_t)(gF1ModeEnabled?(WHERE_Y-12):(WHERE_Y-4)),(int16_t)(TOP_BAR_H+1),(int16_t)80),boxH=min((int16_t)(fontH+8),(int16_t)(88-boxY)),halfH=(boxH+1)/2;
  if(countdownFgSprite.width()!=SCREEN_W||countdownFgSprite.height()<halfH){countdownFgSprite.deleteSprite();countdownFgSprite.setColorDepth(16); countdownFgSprite.createSprite(SCREEN_W,32);}
  if(countdownFgSprite.width()==SCREEN_W&&countdownFgSprite.height()>=halfH){for(int half=0;half<2;half++){int16_t yOff=half*halfH,curH=min(halfH,(int16_t)(boxH-yOff));if(curH<=0)break;fillSpriteWithMaldivesSlice(countdownFgSprite,boxY+yOff,curH);uint16_t aaBg=countdownFgSprite.readPixel(SCREEN_W/2,curH/2);if(useSmooth)countdownFgSprite.loadFont(NotoSansBold36);else{countdownFgSprite.setFreeFont(&FreeSansBold12pt7b);countdownFgSprite.setTextSize(1);}countdownFgSprite.setTextDatum(MC_DATUM);int16_t cx=SCREEN_W/2,cy=(boxH/2)+1-yOff;countdownFgSprite.setTextColor(tft.alphaBlend(175,0x0008,aaBg));countdownFgSprite.drawString(labelText,cx+2,cy+2);countdownFgSprite.setTextColor(gF1ModeEnabled?TFT_WHITE:(isArrived?TFT_GOLD:TFT_WHITE));countdownFgSprite.drawString(labelText,cx,cy);if(useSmooth)countdownFgSprite.unloadFont();countdownFgSprite.pushSprite(0,boxY+yOff,0,0,SCREEN_W,curH);}}
  if(useSmooth)tft.unloadFont();else tft.setFreeFont(nullptr);tft.setTextDatum(TL_DATUM);
}
#ifdef BOARD_WAVESHARE_43C
extern float gWsDockAnim;
int16_t wsLerpY(int16_t yClosed, int16_t yOpen) {
  return yClosed + (int16_t)roundf((float)(yOpen - yClosed) * gWsDockAnim);
}
#else
#endif

#ifdef BOARD_WAVESHARE_43C
static void drawTakeoffAirlinerIcon(TFT_eSprite &spr, int16_t ox, int16_t oy, bool isDim)
{
    const float rad = -0.366519f; // ~21 deg climb angle
    const float c = cosf(rad);
    const float s = sinf(rad);
    const float cx = ox + 30.0f;
    const float cy = oy + 31.0f;

    auto rotX = [&](float x, float y) -> int16_t {
        return (int16_t)lroundf(cx + x * c - y * s);
    };
    auto rotY = [&](float x, float y) -> int16_t {
        return (int16_t)lroundf(cy + x * s + y * c);
    };
    auto fillPoly4 = [&](float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, int16_t dx, int16_t dy, uint16_t col) {
        int16_t px0 = rotX(x0, y0) + dx, py0 = rotY(x0, y0) + dy;
        int16_t px1 = rotX(x1, y1) + dx, py1 = rotY(x1, y1) + dy;
        int16_t px2 = rotX(x2, y2) + dx, py2 = rotY(x2, y2) + dy;
        int16_t px3 = rotX(x3, y3) + dx, py3 = rotY(x3, y3) + dy;
        spr.fillTriangle(px0, py0, px1, py1, px2, py2, col);
        spr.fillTriangle(px0, py0, px2, py2, px3, py3, col);
    };
    auto fillTri = [&](float x0, float y0, float x1, float y1, float x2, float y2, int16_t dx, int16_t dy, uint16_t col) {
        spr.fillTriangle(rotX(x0, y0) + dx, rotY(x0, y0) + dy,
                         rotX(x1, y1) + dx, rotY(x1, y1) + dy,
                         rotX(x2, y2) + dx, rotY(x2, y2) + dy, col);
    };

    const uint16_t shCol      = isDim ? TFT_BLACK : 0x0008;
    const uint16_t bodyCol    = isDim ? 0x5AEB : TFT_WHITE;
    const uint16_t wingTopCol = isDim ? 0x4208 : 0xDEFB;
    const uint16_t crimsonCol = isDim ? 0x4000 : 0xD803; // Emirates-style crimson red
    const uint16_t goldCol    = isDim ? 0x4200 : 0xFEA0;
    const uint16_t winCol     = isDim ? 0x2104 : 0x18E3;

    auto renderPass = [&](int16_t dx, int16_t dy, bool shadowPass) {
        uint16_t cBody   = shadowPass ? shCol : bodyCol;
        uint16_t cWing   = shadowPass ? shCol : wingTopCol;
        uint16_t cTail   = shadowPass ? shCol : crimsonCol;
        uint16_t cBelly  = shadowPass ? shCol : crimsonCol;
        uint16_t cEngine = shadowPass ? shCol : crimsonCol;

        // Far swept wing (above fuselage)
        fillPoly4(-4.0f, -4.0f,  5.0f, -4.0f, -8.0f, -20.0f, -14.0f, -20.0f, dx, dy, cWing);

        // Vertical tail stabilizer (crimson)
        fillPoly4(-25.0f, -3.0f, -15.0f, -3.0f, -23.0f, -19.0f, -30.0f, -19.0f, dx, dy, cTail);
        if (!shadowPass) {
            fillTri(-27.0f, -17.0f, -23.0f, -17.0f, -25.0f, -11.0f, dx, dy, goldCol);
        }

        // Main fuselage upper white body + nose cone
        fillPoly4(-26.0f, -4.5f, 18.0f, -4.5f, 18.0f, 1.5f, -26.0f, 1.5f, dx, dy, cBody);
        fillTri(18.0f, -4.5f, 30.0f, 0.5f, 18.0f, 3.8f, dx, dy, cBody);
        fillTri(-26.0f, -4.5f, -26.0f, 2.5f, -32.0f, -1.0f, dx, dy, cBody);

        // Lower fuselage Emirates crimson livery stripe
        fillPoly4(-25.0f, 1.2f, 22.0f, 1.2f, 18.0f, 4.4f, -23.0f, 4.0f, dx, dy, cBelly);

        // Near swept foreground wing + winglet
        fillPoly4(4.0f, 2.5f, -6.0f, 2.5f, -21.0f, 22.0f, -14.0f, 22.0f, dx, dy, cBody);
        fillTri(-21.0f, 22.0f, -17.0f, 22.0f, -23.0f, 18.0f, dx, dy, cTail);

        // Under-wing crimson engine nacelle
        fillPoly4(-2.0f, 8.5f, 6.0f, 8.5f, 5.0f, 12.5f, -3.0f, 12.5f, dx, dy, cEngine);

        if (!shadowPass) {
            // Cockpit windshield
            fillTri(19.0f, -3.2f, 25.0f, -0.8f, 19.0f, -0.8f, dx, dy, winCol);
            // Cabin window row
            for (int wx = -14; wx <= 12; wx += 4) {
                spr.fillCircle(rotX((float)wx, -1.6f), rotY((float)wx, -1.6f), 1, winCol);
            }
        }
    };

    if (!isDim) {
        renderPass(4, 4, true);
        renderPass(2, 2, true);
    }
    renderPass(0, 0, false);
}
#endif
static void drawWaveshareTakeoffPlane(TFT_eSprite &spr, int16_t x, int16_t cy, uint16_t shadowCol, bool isDim)
{
  const uint16_t crimson   = isDim ? 0x6000 : 0xD8A4;
  const uint16_t fuselageW = isDim ? 0x5AEB : TFT_WHITE;
  const uint16_t wingLight = isDim ? 0x4A69 : 0xDEFB;
  const uint16_t wingShade = isDim ? 0x39E7 : 0x9CD3;
  const uint16_t goldCol   = isDim ? 0x6300 : TFT_GOLD;
  const uint16_t winCol    = isDim ? 0x2104 : 0x18E3;

  auto drawPlanePass = [&](int16_t ox, int16_t oy, bool shadowPass) {
    int16_t bx = x + ox;
    int16_t by = cy + oy;

    uint16_t cTail  = shadowPass ? shadowCol : crimson;
    uint16_t cBody  = shadowPass ? shadowCol : fuselageW;
    uint16_t cTrim  = shadowPass ? shadowCol : crimson;
    uint16_t cWingT = shadowPass ? shadowCol : wingLight;
    uint16_t cWingB = shadowPass ? shadowCol : wingShade;

    // Far/upper swept wing
    spr.fillTriangle(bx + 24, by - 2, bx + 42, by - 8, bx + 14, by - 24, cWingB);
    spr.fillTriangle(bx + 14, by - 24, bx + 20, by - 24, bx + 42, by - 8, cWingB);

    // Tail fin (Emirates crimson)
    spr.fillTriangle(bx + 4, by + 10, bx + 16, by + 5, bx + 2, by - 14, cTail);
    spr.fillTriangle(bx + 2, by - 14, bx + 8, by - 14, bx + 16, by + 5, cTail);
    if (!shadowPass) {
      spr.drawLine(bx + 5, by - 9, bx + 10, by - 1, goldCol);
    }

    // Horizontal rear stabilizer
    spr.fillTriangle(bx + 2, by + 12, bx + 12, by + 8, bx + 1, by + 18, cWingB);

    // Fuselage body angled ~24 deg upward-right
    spr.fillTriangle(bx + 5, by + 11, bx + 8, by + 17, bx + 54, by - 8, cBody);
    spr.fillTriangle(bx + 5, by + 11, bx + 54, by - 8, bx + 51, by - 14, cBody);
    // Nose cone
    spr.fillTriangle(bx + 51, by - 14, bx + 54, by - 8, bx + 63, by - 15, cBody);
    spr.fillCircle(bx + 53, by - 11, 3, cBody);

    // Lower belly crimson livery stripe
    spr.drawLine(bx + 8, by + 16, bx + 54, by - 8, cTrim);
    spr.drawLine(bx + 9, by + 17, bx + 53, by - 7, cTrim);

    // Near/lower swept wing + under-wing engine pod
    spr.fillTriangle(bx + 26, by + 5, bx + 43, by - 2, bx + 20, by + 25, cWingT);
    spr.fillTriangle(bx + 20, by + 25, bx + 27, by + 25, bx + 43, by - 2, cWingT);
    spr.fillRoundRect(bx + 30, by + 8, 11, 5, 2, cWingB);

    if (!shadowPass) {
      // Cockpit & cabin window dots
      spr.fillTriangle(bx + 49, by - 12, bx + 55, by - 14, bx + 54, by - 11, winCol);
      for (int i = 0; i < 6; i++) {
        int16_t wx = bx + 16 + i * 5;
        int16_t wy = by + 6 - (int16_t)roundf(i * 2.25f);
        spr.fillRect(wx, wy, 2, 2, winCol);
      }
    }
  };

  if (!isDim) {
    drawPlanePass(4, 4, true);
    drawPlanePass(2, 2, true);
  }
  drawPlanePass(0, 0, false);
}
void drawCountdownLeft(int days, int hours, int mins, int secs, bool showColon, bool isArrived, time_t rawLocal)
{
  if (gF1ModeEnabled && !inDimClockMode) return;
  const bool bigCd = (DISP_W >= 600);
  const int16_t boxH = bigCd ? 104 : 52;
#ifdef BOARD_WAVESHARE_43C
  static int16_t sLastWsClockY = -1;
  const int16_t boxY = inDimClockMode ? ((SCREEN_H - boxH) / 2) : (bigCd ? wsLerpY(302, 260) : 164);
  if (bigCd && !inDimClockMode && sLastWsClockY >= 0 && sLastWsClockY != boxY) {
    int16_t minY = min(sLastWsClockY, boxY);
    int16_t maxY = max((int16_t)(sLastWsClockY + boxH), (int16_t)(boxY + boxH));
    int16_t spanH = maxY - minY;
    if (spanH > 0 && spanH <= 180) {
      TFT_eSprite cleanSpr(&tft);
      cleanSpr.setColorDepth(16);
      if (cleanSpr.createSprite(SCREEN_W, spanH) != nullptr) {
        fillSpriteWithMaldivesSlice(cleanSpr, minY, spanH);
        cleanSpr.pushSprite(0, minY);
        cleanSpr.deleteSprite();
      }
    }
  }
  if (bigCd) sLastWsClockY = inDimClockMode ? -1 : boxY;
#else
  const int16_t boxY = inDimClockMode ? ((SCREEN_H - boxH) / 2) : (bigCd ? 306 : 164);
#endif
  const int16_t halfH = boxH / 2;
  HolidayState _hsNow = getHolidayState(rawLocal); int activeMode = (countdownClockMode == 0) ? ((_hsNow == HOLIDAY_ACTIVE) ? 1 : ((_hsNow == HOLIDAY_ENDED) ? 2 : 0)) : countdownClockMode;
  uint16_t mainCol = inDimClockMode ? 0x5AEB : gClockColor565;
  uint16_t shadowCol = (inDimClockMode || gClockColorIsBright) ? 0x0008 : TFT_WHITE;
  char mainStr[20];
  if (activeMode == 0) {
    if (days > 0) snprintf(mainStr, sizeof(mainStr), "%d.%02d:%02d:%02d", constrain(days, 0, 999), hours, mins, secs);
    else snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", hours, mins, secs);
  } else {
    struct tm dispTm = {};
    if (activeMode == 1) { long effOffset = hasDestUtcOffset ? getEffectiveDestOffsetSec() : (gIslandPlusOne ? 3600L : 0L); time_t destEp = time(nullptr) + effOffset; gmtime_r(&destEp, &dispTm); }
    else { time_t homeEp = getHomeLocalEpoch(rawLocal); gmtime_r(&homeEp, &dispTm); }
    snprintf(mainStr, sizeof(mainStr), "%02d:%02d:%02d", dispTm.tm_hour, dispTm.tm_min, dispTm.tm_sec);
  }
  int len = strlen(mainStr);
  bool compact = (len >= 11);
  const int16_t digitW = (compact ? 27 : 28) * (bigCd ? 2 : 1), sepW = (compact ? 11 : 13) * (bigCd ? 2 : 1);
  int16_t totalW = 0;
  for (int i = 0; i < len; i++) totalW += (mainStr[i] == 58 || mainStr[i] == 46) ? sepW : digitW;
  const int16_t startX = (SCREEN_W - totalW) / 2;

#ifdef BOARD_WAVESHARE_43C
  if (bigCd) {
    if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < boxH) {
      countdownFgSprite.deleteSprite();
      countdownFgSprite.setColorDepth(16);
      if (countdownFgSprite.createSprite(SCREEN_W, 112) == nullptr) return;
    }
    countdownFgSprite.setSwapBytes(true);
    if (inDimClockMode) countdownFgSprite.fillSprite(TFT_BLACK);
    else fillSpriteWithMaldivesSlice(countdownFgSprite, boxY, boxH);
    countdownFgSprite.setSwapBytes(true);
    uint16_t shCol = inDimClockMode ? TFT_BLACK : 0x0008;
    countdownFgSprite.loadFont(NotoSansBold36);
    countdownFgSprite.setTextSize(2);
    countdownFgSprite.setTextDatum(MC_DATUM);
    const int16_t bDigitW = compact ? 45 : 48;
    const int16_t bSepW   = compact ? 18 : 20;
    const bool showPlaneIcon = (activeMode == 0 && !inDimClockMode);
    const int16_t planeIconW = 68;
    const int16_t planeGapW  = 16;
    int16_t bTotalW = 0;
    for (int i = 0; i < len; i++) bTotalW += (mainStr[i] == 58 || mainStr[i] == 46) ? bSepW : bDigitW;
    if (showPlaneIcon) bTotalW += (planeGapW + planeIconW);
    const int16_t bStartX = (SCREEN_W - bTotalW) / 2;
    auto drawPass = [&](int16_t dx, int16_t dy, uint16_t fg) {
      int16_t cx = bStartX;
      char chStr[2] = {0, 0};
      for (int i = 0; i < len; i++) {
        char ch = mainStr[i];
        int16_t cw = (ch == 58 || ch == 46) ? bSepW : bDigitW;
        uint16_t drawCol = fg;
        if (ch == 58 && !showColon) { drawCol = inDimClockMode ? 0x2104 : tft.alphaBlend(85, fg, shCol); }
        countdownFgSprite.setTextColor(drawCol);
        chStr[0] = ch;
        countdownFgSprite.drawString(chStr, cx + (cw / 2) + dx, (boxH / 2) + 2 + dy);
        cx += cw;
      }
    };
    if (!inDimClockMode) { drawPass(4, 4, shCol); drawPass(2, 2, shCol); }
    drawPass(0, 0, mainCol);
    if (showPlaneIcon) {
      int16_t planeX = bStartX + (bTotalW - planeIconW);
      drawWaveshareTakeoffPlane(countdownFgSprite, planeX, (boxH / 2) + 2, shCol, inDimClockMode);
    }
    countdownFgSprite.setTextSize(1);
    countdownFgSprite.unloadFont();
    countdownFgSprite.setTextDatum(TL_DATUM);
    countdownFgSprite.pushSprite(0, boxY, 0, 0, SCREEN_W, boxH);
    return;
  }
#endif

  if (countdownFgSprite.width() != SCREEN_W || countdownFgSprite.height() < halfH) { countdownFgSprite.deleteSprite(); countdownFgSprite.setColorDepth(16); if (countdownFgSprite.createSprite(SCREEN_W, halfH) == nullptr) return; }
  for (int half = 0; half < 2; half++) {
    int16_t yOff = half * halfH;
    if (inDimClockMode) countdownFgSprite.fillSprite(TFT_BLACK); else fillSpriteWithMaldivesSlice(countdownFgSprite, boxY + yOff, halfH);
    uint16_t aaBg = inDimClockMode ? TFT_BLACK : countdownFgSprite.readPixel(SCREEN_W / 2, halfH / 2);
    uint16_t shCol = tft.alphaBlend(185, shadowCol, aaBg);
    countdownFgSprite.loadFont(NotoSansBold48Digits); countdownFgSprite.setTextDatum(MC_DATUM);
    int16_t cy = (boxH / 2) + 1 - yOff;
    auto drawPass = [&](int16_t dx, int16_t dy, uint16_t fg) {
      int16_t cx = startX; char chStr[2] = {0, 0};
      for (int i = 0; i < len; i++) {
        char ch = mainStr[i]; int16_t cellW = (ch == 58 || ch == 46) ? sepW : digitW;
        if (ch == 58 && !showColon) { cx += cellW; continue; }
        countdownFgSprite.setTextColor(fg); chStr[0] = ch;
        countdownFgSprite.drawString(chStr, cx + (cellW / 2) + dx, cy + dy); cx += cellW;
      }
    };
    if (!inDimClockMode) drawPass(2, 2, shCol);
    drawPass(0, 0, mainCol); countdownFgSprite.unloadFont(); countdownFgSprite.setTextDatum(TL_DATUM);
    countdownFgSprite.pushSprite(0, boxY + yOff, 0, 0, SCREEN_W, halfH);
  }
}

void hideClockModePill() {
  if (!isClockModePillVisible) return; isClockModePillVisible = false;
  if (inDimClockMode) tft.fillRect(0, (SCREEN_H / 2) + 40, SCREEN_W, 24, TFT_BLACK);
  else { const int16_t stripY = SCREEN_H - 26, stripH = SCREEN_H - stripY; fillSpriteWithMaldivesSlice(countdownFgSprite, stripY, stripH); countdownFgSprite.pushSprite(0, stripY, 0, 0, SCREEN_W, stripH); }
}
void showClockModePill(bool isArrived) {
  if (isForecastPillVisible) hideForecastPill();
  HolidayState _hsNow = getHolidayState(time(nullptr)); int activeMode = (countdownClockMode == 0) ? ((_hsNow == HOLIDAY_ACTIVE) ? 1 : ((_hsNow == HOLIDAY_ENDED) ? 2 : 0)) : countdownClockMode;
  String label = (activeMode == 1 && hasDestUtcOffset) ? (String(gWhere) + " Time") : ((activeMode == 1 || activeMode == 2) ? "Local Time" : "Countdown");
  const bool bigP = (SCREEN_W >= 600);
  int16_t stripH = bigP ? 36 : 24, stripY = inDimClockMode ? (SCREEN_H / 2 + (bigP ? 64 : 40)) : (SCREEN_H - stripH - (bigP ? 84 : 2)), pillY = 2, pillH = stripH - 4;
  TFT_eSprite bgSpr(&tft), fgSpr(&tft); bgSpr.setColorDepth(16); if (bgSpr.createSprite(SCREEN_W, stripH) == nullptr) return;
  if (inDimClockMode) bgSpr.fillSprite(TFT_BLACK); else fillSpriteWithMaldivesSlice(bgSpr, stripY, stripH);
  fgSpr.setColorDepth(8); if (fgSpr.createSprite(SCREEN_W, stripH) == nullptr) { bgSpr.deleteSprite(); return; }
  fgSpr.fillSprite(TFT_BLACK); fgSpr.setFreeFont(nullptr); fgSpr.setTextFont(2); fgSpr.setTextSize(1);
  int16_t pillW = fgSpr.textWidth(label, 2) + 26, pillX = (SCREEN_W - pillW) / 2;
  fgSpr.fillRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_NAVY); fgSpr.drawRoundRect(pillX, pillY, pillW, pillH, pillH / 2, TFT_DARKCYAN);
  fgSpr.fillCircle(pillX + 10, pillY + (pillH / 2), 3, TFT_CYAN); fgSpr.setTextDatum(ML_DATUM); fgSpr.setTextColor(TFT_WHITE, TFT_NAVY);
  fgSpr.drawString(label, pillX + 18, pillY + (pillH / 2), 2);
  for (int16_t y = 0; y < stripH; y++) for (int16_t x = 0; x < SCREEN_W; x++) { uint16_t fgPix = fgSpr.readPixel(x, y); if (fgPix != TFT_BLACK) bgSpr.drawPixel(x, y, tft.alphaBlend((fgPix <= 0x001F) ? 95 : 225, fgPix, bgSpr.readPixel(x, y))); }
  fgSpr.deleteSprite(); bgSpr.pushSprite(0, stripY); bgSpr.deleteSprite(); isClockModePillVisible = true; clockModePillShownMs = millis();
}
void cycleCountdownClockMode(bool isArrived) {
  HolidayState _hsTap = getHolidayState(time(nullptr)); if (_hsTap == HOLIDAY_ENDED) { countdownClockMode = 2; } else if (_hsTap == HOLIDAY_ACTIVE) { countdownClockMode = (countdownClockMode == 2) ? 1 : 2; }
  else { countdownClockMode = (countdownClockMode + 1) % 3; if (countdownClockMode == 1 && !hasDestUtcOffset) countdownClockMode = 2; }
  const int beeps[] = {784, 1047, 1319}; playBeep(beeps[countdownClockMode], 45); showClockModePill(isArrived);
}
void openSystemTelemetryScreen() {
  topTimeSprite.deleteSprite(); countdownFgSprite.deleteSprite(); drawModernHeader("System Stats");
  const bool big = (DISP_W >= 600); const uint8_t fnt = big ? 4 : 2; const int16_t hdrH = big ? 48 : 28, footY = DISP_H - (big ? 74 : 49), backW = big ? 160 : 94, backH = big ? 52 : 34, backX = DISP_W - backW - (big ? 20 : 10), btnY = footY + (big ? 12 : 6);
  tft.drawFastHLine(12, footY, DISP_W - 24, 0x3186); drawModernButton(backX, btnY, backW, backH, "Back", 0x6000, 0xF800, TFT_WHITE);
  auto renderStats = [&]() {
    tft.fillRect(0, hdrH + 2, DISP_W, footY - hdrH - 4, TFT_BLACK);
    const int16_t cardX = big ? 24 : 10, cardW = DISP_W - (cardX * 2), gap = big ? 16 : 6, c1Y = hdrH + (big ? 16 : 4), cardH = ((footY - c1Y - (big ? 16 : 7)) - gap) / 2, c2Y = c1Y + cardH + gap, rStep = big ? 36 : 20, rOff = big ? 24 : 12;
    tft.fillRoundRect(cardX, c1Y, cardW, cardH, 8, 0x18E3); tft.drawRoundRect(cardX, c1Y, cardW, cardH, 8, 0x3186);
    tft.fillRoundRect(cardX, c2Y, cardW, cardH, 8, 0x18E3); tft.drawRoundRect(cardX, c2Y, cardW, cardH, 8, 0x3186);
    tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); unsigned long upSec = millis() / 1000UL;
    tft.setTextDatum(ML_DATUM); tft.setTextColor(TFT_GOLD, 0x18E3); tft.drawString("Hardware & Memory", cardX + 14, c1Y + rOff, fnt);
    tft.setTextColor(TFT_SILVER, 0x18E3);
    tft.drawString("Heap: " + String(ESP.getFreeHeap() / 1024) + " KB (Min " + String(ESP.getMinFreeHeap() / 1024) + " KB)", cardX + 14, c1Y + rOff + rStep, fnt);
    tft.drawString("PSRAM: " + String(ESP.getFreePsram() / 1024) + " KB  |  Up: " + String(upSec / 3600UL) + "h " + String((upSec % 3600UL) / 60UL) + "m", cardX + 14, c1Y + rOff + (rStep * 2), fnt);
    tft.setTextColor(0x3E7F, 0x18E3); tft.drawString("Network & Firmware", cardX + 14, c2Y + rOff, fnt);
    tft.setTextColor(TFT_SILVER, 0x18E3);
    String wifiLine = (WiFi.status() == WL_CONNECTED) ? (WiFi.SSID() + " (" + String(WiFi.RSSI()) + " dBm)") : "Disconnected";
    tft.drawString("Wi-Fi: " + wifiLine, cardX + 14, c2Y + rOff + rStep, fnt);
    tft.drawString("FW: " + String(FW_VERSION) + "  |  MaxLoop: " + String(gMaxLoopMs) + " ms", cardX + 14, c2Y + rOff + (rStep * 2), fnt);
    tft.setTextDatum(TL_DATUM);
  };
  renderStats(); unsigned long lastRefreshMs = millis(); bool wasTouching = true; uint16_t tx, ty;
  while (true) { otaServer.handleClient(); LcarsAudio::update(); if (millis() - lastRefreshMs >= 2000UL) { lastRefreshMs = millis(); renderStats(); } bool touching = getTouchPixel(tx, ty); if (touching && !wasTouching && tx >= backX && tx <= (backX + backW) && ty >= btnY && ty <= (btnY + backH)) { LcarsAudio::beepLow(); break; } wasTouching = touching; delay(25); }
}
void openWebPortalScreen() {
  topTimeSprite.deleteSprite(); countdownFgSprite.deleteSprite();
  const bool big = (DISP_W >= 600); const uint8_t fnt = big ? 4 : 2; const int16_t hdrH = big ? 48 : 28, footY = DISP_H - (big ? 74 : 49), iconBtnW = big ? 76 : 46, iconGap = big ? 14 : 6, infoX = big ? 24 : 10, wifiX = infoX + iconBtnW + iconGap, graphX = wifiX + iconBtnW + iconGap, backW = big ? 160 : 94, backH = big ? 52 : 34, backX = DISP_W - backW - (big ? 24 : 10), btnY = footY + (big ? 12 : 6);
  auto drawSettingsQrPage = [&]() {
    drawModernHeader("Settings"); tft.drawFastHLine(12, footY, DISP_W - 24, 0x3186);
    for (int16_t bx : {infoX, wifiX, graphX}) { tft.fillRoundRect(bx, btnY, iconBtnW, backH, 7, 0x18E3); tft.drawRoundRect(bx, btnY, iconBtnW, backH, 7, 0x4B95); }
    int16_t icx = infoX + iconBtnW / 2, icy = btnY + backH / 2; tft.drawCircle(icx, icy, 9, 0x5E7F); tft.fillCircle(icx, icy - 4, 1, TFT_WHITE); tft.fillRect(icx - 1, icy - 1, 3, 6, TFT_WHITE);
    int16_t wcx = wifiX + iconBtnW / 2, wcy = btnY + backH / 2 + 6; tft.fillCircle(wcx, wcy, 2, TFT_WHITE); tft.drawArc(wcx, wcy, 6, 5, 135, 225, TFT_SILVER, 0x18E3); tft.drawArc(wcx, wcy, 10, 9, 135, 225, TFT_WHITE, 0x18E3); tft.drawArc(wcx, wcy, 14, 13, 135, 225, 0x5E7F, 0x18E3);
    int16_t gcx = graphX + iconBtnW / 2, gcy = btnY + backH / 2; tft.drawRoundRect(gcx - 13, gcy - 9, 26, 18, 2, TFT_SILVER); tft.fillRect(gcx - 11, gcy - 7, 22, 14, 0x0922); tft.drawLine(gcx - 10, gcy + 1, gcx - 6, gcy + 1, 0x2F6B); tft.drawLine(gcx - 6, gcy + 1, gcx - 3, gcy - 5, 0x2F6B); tft.drawLine(gcx - 3, gcy - 5, gcx + 1, gcy + 5, 0x2F6B); tft.drawLine(gcx + 1, gcy + 5, gcx + 4, gcy - 1, 0x2F6B); tft.drawLine(gcx + 4, gcy - 1, gcx + 10, gcy - 1, 0x2F6B);
    drawModernButton(backX, btnY, backW, backH, "Back", 0x0A4F, 0x3E7F, TFT_WHITE);
    const int16_t cardX = big ? 24 : 10, cardY = hdrH + (big ? 16 : 4), cardW = DISP_W - (cardX * 2), cardH = footY - cardY - (big ? 16 : 7);
    tft.fillRoundRect(cardX, cardY, cardW, cardH, 8, 0x18E3); tft.drawRoundRect(cardX, cardY, cardW, cardH, 8, 0x4B95);
    String ipUrl = "http://" + WiFi.localIP().toString(), mdnsUrl = "http://" + String(otaHostname) + ".local";
    const int16_t qrBoxSize = big ? 240 : 116, qrBoxX = cardX + (big ? 24 : 12), qrBoxY = cardY + ((cardH - qrBoxSize) / 2);
    drawQrCodeCard(qrBoxX, qrBoxY, qrBoxSize, ipUrl);
    int16_t rx = qrBoxX + qrBoxSize + (big ? 28 : 10), maxTxtW = (cardX + cardW) - rx - 12;
    tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(TL_DATUM); tft.setTextColor(TFT_WHITE, 0x18E3);
    tft.drawString("Scan QR to change", rx, cardY + (big ? 28 : 14), fnt); tft.drawString("settings, or browse to:", rx, cardY + (big ? 58 : 31), fnt);
    tft.setTextColor(0x07E0, 0x18E3); tft.drawString(ipUrl, rx, cardY + (big ? 104 : 54), fnt);
    tft.setTextColor(0x5E7F, 0x18E3); tft.drawString(mdnsUrl, rx, cardY + (big ? 138 : 73), fnt);
    tft.setTextColor(TFT_GOLD, 0x18E3); tft.drawString("Must be on Wi-Fi:", rx, cardY + (big ? 196 : 102), fnt);
    String ssidStr = (WiFi.status() == WL_CONNECTED) ? WiFi.SSID() : String("Not connected");
    while (ssidStr.length() > 8 && tft.textWidth(ssidStr, fnt) > maxTxtW) ssidStr.remove(ssidStr.length() - 1);
    tft.setTextColor(TFT_SILVER, 0x18E3); tft.drawString(ssidStr, rx, cardY + (big ? 228 : 119), fnt);
  };
  drawSettingsQrPage(); bool wasTouching = true; uint16_t tx, ty;
  while (true) {
    otaServer.handleClient(); LcarsAudio::update(); bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching && ty >= btnY && ty <= (btnY + backH)) {
      if (tx >= infoX && tx <= (infoX + iconBtnW)) { LcarsAudio::beepHigh(); openSystemTelemetryScreen(); drawSettingsQrPage(); }
      else if (tx >= wifiX && tx <= (wifiX + iconBtnW)) { LcarsAudio::beepHigh(); openWifiSetupDirect(false); drawSettingsQrPage(); }
      else if (tx >= graphX && tx <= (graphX + iconBtnW)) { LcarsAudio::beepHigh(); showSystemMonitorScreen(); drawSettingsQrPage(); }
      else if (tx >= backX && tx <= (backX + backW)) { LcarsAudio::beepLow(); break; }
    }
    wasTouching = touching; delay(25);
  }
}
static void drawInAppSetupLayout() {
  const bool big = (DISP_W >= 600); const uint8_t fnt = big ? 4 : 2; const int16_t hdrH = big ? 48 : 28, mainStartX = big ? 20 : 7, mainStartY = hdrH + (big ? 16 : 6), mainGapX = big ? 16 : 8, mainGapY = big ? 14 : 6, mainW = (DISP_W - (mainStartX * 2) - mainGapX) / 2, mainH = big ? 114 : 56, togGap = big ? 14 : 6, botY = mainStartY + (2 * (mainH + mainGapY)) + (big ? 8 : 2), togH = DISP_H - botY - (big ? 18 : 8), togW = (DISP_W - (mainStartX * 2) - (togGap * 3)) / 4, startBtnX = mainStartX + 3 * (togW + togGap), startBtnW = togW;
  const uint16_t BG_MAIN = 0x0841, TILE_BG = 0x18E3, TILE_BORDER = 0x4B95, TOG_BG = 0x3186, TOG_BORDER = 0x83A0;
  auto mainX = [&](int c) -> int16_t { return mainStartX + c * (mainW + mainGapX); };
  auto mainY = [&](int r) -> int16_t { return mainStartY + r * (mainH + mainGapY); };
  auto togX  = [&](int i) -> int16_t { return mainStartX + i * (togW + togGap); };
  auto drawFrame = [&](int16_t x, int16_t y, int16_t w, int16_t h, uint16_t bg, uint16_t bd) { tft.fillRoundRect(x, y, w, h, 8, bg); tft.drawRoundRect(x, y, w, h, 8, bd); };
  auto drawLbl = [&](int16_t cx, int16_t y, const char *lbl, uint16_t bg, uint16_t col = TFT_WHITE) { tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(MC_DATUM); tft.setTextColor(col, bg); tft.drawString(lbl, cx, y, fnt); };
  tft.fillScreen(BG_MAIN); tft.fillRoundRect(10, (hdrH - (big ? 26 : 18)) / 2, 5, big ? 26 : 18, 2, 0x3E7F);
  tft.setFreeFont(nullptr); tft.setTextFont(fnt); tft.setTextSize(1); tft.setTextDatum(ML_DATUM); tft.setTextColor(TFT_WHITE, BG_MAIN); tft.drawString("Status", 22, hdrH / 2, fnt);
  tft.setTextDatum(MR_DATUM); tft.setTextColor(TFT_SILVER, BG_MAIN); String verStr = String(FW_VERSION); if (!verStr.startsWith("v")) verStr = "v" + verStr; tft.drawString(verStr, DISP_W - 14, hdrH / 2, fnt); tft.drawFastHLine(0, hdrH, DISP_W, 0x2965);
  const int16_t iconOffY = big ? 36 : 20, lblOffY = big ? 88 : 44, togLblY = botY + togH - (big ? 24 : 14);
  drawFrame(mainX(0), mainY(0), mainW, mainH, TILE_BG, TILE_BORDER);
  { int16_t cx = mainX(0) + mainW / 2, cy = mainY(0) + iconOffY, dcx = gWeatherEnabled ? (cx - 14) : cx; uint16_t dropCol = gWeatherEnabled ? 0x5E7F : TFT_DARKGREY, innerCol = gWeatherEnabled ? 0x1A68 : 0x2104; tft.fillCircle(dcx, cy + 3, 10, dropCol); tft.fillTriangle(dcx - 10, cy + 1, dcx + 10, cy + 1, dcx, cy - 13, dropCol); tft.fillCircle(dcx, cy + 3, 6, innerCol); tft.fillTriangle(dcx - 6, cy + 1, dcx + 6, cy + 1, dcx, cy - 9, innerCol); tft.drawLine(dcx - 5, cy, dcx - 2, cy - 5, gWeatherEnabled ? TFT_WHITE : TFT_SILVER); if (gWeatherEnabled) { tft.setTextDatum(ML_DATUM); tft.setTextColor(TFT_WHITE, TILE_BG); tft.drawString(gRainAsPercent ? "%" : "mm", dcx + 15, cy + 1, fnt); } drawLbl(cx, mainY(0) + lblOffY, "Rain", TILE_BG, gWeatherEnabled ? TFT_WHITE : TFT_SILVER); }
  drawFrame(mainX(1), mainY(0), mainW, mainH, TILE_BG, TILE_BORDER);
  { int16_t cx = mainX(1) + mainW / 2, cy = mainY(0) + iconOffY; tft.drawFastHLine(cx - 34, cy, 68, TFT_SILVER); for (int16_t wx : {(int16_t)(cx - 33), (int16_t)(cx + 16)}) for (int16_t wy : {(int16_t)(cy - 12), (int16_t)(cy + 3)}) { tft.fillRect(wx, wy, 17, 9, 0x1B9F); tft.drawRect(wx, wy, 17, 9, 0x7E7F); } tft.fillRoundRect(cx - 11, cy - 5, 22, 10, 3, TFT_WHITE); tft.fillRect(cx - 4, cy - 6, 8, 12, TFT_GOLD); drawLbl(cx, mainY(0) + lblOffY, "ISS", TILE_BG); }
  drawFrame(mainX(0), mainY(1), mainW, mainH, TILE_BG, TILE_BORDER);
  { int16_t cx = mainX(0) + mainW / 2, cy = mainY(1) + iconOffY; tft.drawEllipse(cx, cy, 28, 7, 0xCE59); tft.fillCircle(cx, cy, 11, 0xE580); tft.fillCircle(cx - 3, cy - 3, 8, 0xFEA0); drawLbl(cx, mainY(1) + lblOffY, "Planets", TILE_BG); }
  drawFrame(mainX(1), mainY(1), mainW, mainH, TILE_BG, TILE_BORDER);
  { int16_t cx = mainX(1) + mainW / 2, cy = mainY(1) + iconOffY; for (int a = 0; a < 8; a++) { float rad = a * 0.785398f; tft.fillCircle(cx + (int16_t)roundf(cosf(rad) * 11.5f), cy + (int16_t)roundf(sinf(rad) * 11.5f), 3, TFT_SILVER); } tft.fillCircle(cx, cy, 9, TFT_SILVER); tft.fillCircle(cx, cy, 4, TILE_BG); drawLbl(cx, mainY(1) + lblOffY, "Settings", TILE_BG); }
  drawFrame(togX(0), botY, togW, togH, TOG_BG, TOG_BORDER);
  { int16_t cx = togX(0) + togW / 2, cy = gSoundEnabled ? (botY + togH / 2) : (botY + (big ? 44 : 27)); tft.fillRoundRect(cx - 18, cy - 6, 9, 13, 2, gSoundEnabled ? 0xCE59 : 0x5AEB); tft.fillTriangle(cx - 10, cy - 6, cx + 3, cy - 14, cx + 3, cy + 14, gSoundEnabled ? TFT_WHITE : 0x8410); if (gSoundEnabled) { tft.drawArc(cx + 3, cy, 10, 8, 45, 135, 0x5E7F, TOG_BG); tft.drawArc(cx + 3, cy, 16, 14, 45, 135, TFT_GOLD, TOG_BG); } else { tft.drawLine(cx + 8, cy - 6, cx + 18, cy + 6, 0xF800); tft.drawLine(cx + 18, cy - 6, cx + 8, cy + 6, 0xF800); drawLbl(cx, togLblY, "Muted", TOG_BG, TFT_SILVER); } }
  drawFrame(togX(1), botY, togW, togH, TOG_BG, TOG_BORDER);
  { int16_t cx = togX(1) + togW / 2, cy = gDimmerEnabled ? (botY + (big ? 44 : 27)) : (botY + togH / 2); tft.fillCircle(cx, cy, 17, gDimmerEnabled ? 0x10A4 : 0x18E3); tft.fillCircle(cx - 3, cy + 1, 12, gDimmerEnabled ? 0xFD20 : 0x5AEB); tft.fillCircle(cx + 4, cy - 4, 10, gDimmerEnabled ? 0x10A4 : 0x18E3); if (gDimmerEnabled) drawLbl(cx, togLblY, "Dim On", TOG_BG, TFT_WHITE); }
  drawFrame(togX(2), botY, togW, togH, TOG_BG, TOG_BORDER);
  { int16_t cx = togX(2) + togW / 2, cy = botY + (big ? 44 : 27); if (gF1ModeEnabled) { const uint16_t F1_RED = 0xE8E0; tft.fillTriangle(cx - 26, cy + 8, cx - 16, cy - 8, cx - 20, cy + 8, F1_RED); tft.fillRect(cx - 14, cy - 8, 25, 5, F1_RED); tft.fillRect(cx - 9, cy - 2, 16, 4, F1_RED); tft.fillTriangle(cx + 9, cy + 8, cx + 18, cy - 8, cx + 24, cy - 8, F1_RED); tft.fillTriangle(cx + 9, cy + 8, cx + 24, cy - 8, cx + 15, cy + 8, F1_RED); } else { tft.fillCircle(cx + 11, cy - 9, 5, 0xFEA0); tft.fillRect(cx - 21, cy + 10, 42, 3, 0x259A); tft.fillEllipse(cx - 2, cy + 11, 17, 3, 0xFEA0); tft.drawFastVLine(cx - 3, cy - 5, 15, 0xA280); tft.drawLine(cx - 3, cy - 5, cx - 17, cy - 9, 0x2F6B); tft.drawLine(cx - 3, cy - 5, cx + 11, cy - 9, 0x2F6B); } drawLbl(cx, togLblY, "Mode", TOG_BG, TFT_WHITE); }
  drawFrame(startBtnX, botY, startBtnW, togH, 0x2D88, 0x5F73); int16_t scx = startBtnX + startBtnW / 2, scy = botY + togH / 2; tft.fillTriangle(scx - 9, scy - 13, scx - 9, scy + 13, scx + 13, scy, TFT_WHITE); tft.setTextDatum(TL_DATUM);
}
void openInAppSetup() {
  const bool big = (DISP_W >= 600); const int16_t hdrH = big ? 48 : 28, mainStartX = big ? 20 : 7, mainStartY = hdrH + (big ? 16 : 6), mainGapX = big ? 16 : 8, mainGapY = big ? 14 : 6, mainW = (DISP_W - (mainStartX * 2) - mainGapX) / 2, mainH = big ? 114 : 56, togGap = big ? 14 : 6, botY = mainStartY + (2 * (mainH + mainGapY)) + (big ? 8 : 2), togH = DISP_H - botY - (big ? 18 : 8), togW = (DISP_W - (mainStartX * 2) - (togGap * 3)) / 4, startBtnX = mainStartX + 3 * (togW + togGap);
  auto mainX = [&](int c) -> int16_t { return mainStartX + c * (mainW + mainGapX); };
  auto mainY = [&](int r) -> int16_t { return mainStartY + r * (mainH + mainGapY); };
  auto togX  = [&](int i) -> int16_t { return mainStartX + i * (togW + togGap); };
  topTimeSprite.deleteSprite(); countdownFgSprite.deleteSprite(); drawInAppSetupLayout(); bool wasTouching = true; uint16_t tx, ty;
  while (true) {
    otaServer.handleClient(); LcarsAudio::update(); bool touching = getTouchPixel(tx, ty);
    if (touching && !wasTouching) {
      if (tx >= mainX(0) && tx <= mainX(0) + mainW && ty >= mainY(0) && ty <= mainY(0) + mainH) { if (!gWeatherEnabled) { gWeatherEnabled = true; gRainAsPercent = false; } else if (!gRainAsPercent) gRainAsPercent = true; else gWeatherEnabled = false; prefs.begin("display", false); prefs.putBool("weather_enabled", gWeatherEnabled); prefs.putBool("rain_as_percent", gRainAsPercent); prefs.end(); playBeep(980, 45); drawInAppSetupLayout(); }
      else if (tx >= mainX(1) && tx <= mainX(1) + mainW && ty >= mainY(0) && ty <= mainY(0) + mainH) { playBeep(1047, 50); openIssTrackerScreen(); drawInAppSetupLayout(); }
      else if (tx >= mainX(0) && tx <= mainX(0) + mainW && ty >= mainY(1) && ty <= mainY(1) + mainH) { playBeep(1047, 50); openPlanetsTrackerScreen(); drawInAppSetupLayout(); }
      else if (tx >= mainX(1) && tx <= mainX(1) + mainW && ty >= mainY(1) && ty <= mainY(1) + mainH) { playBeep(880, 50); openWebPortalScreen(); drawInAppSetupLayout(); }
      else if (ty >= botY - 4 && ty <= (botY + togH + 6)) {
        if (tx >= togX(0) && tx <= togX(0) + togW) { gSoundEnabled = !gSoundEnabled; LcarsAudio::setEnabled(gSoundEnabled); prefs.begin("display", false); prefs.putBool("sound_enabled", gSoundEnabled); prefs.end(); if (gSoundEnabled) playBeep(1047, 50); drawInAppSetupLayout(); }
        else if (tx >= togX(1) && tx <= togX(1) + togW) { gDimmerEnabled = !gDimmerEnabled; prefs.begin("display", false); prefs.putBool("auto_dim", gDimmerEnabled); prefs.end(); playBeep(980, 45); drawInAppSetupLayout(); }
        else if (tx >= togX(2) && tx <= togX(2) + togW) { gF1ModeEnabled = !gF1ModeEnabled; prefs.begin("display", false); prefs.putBool("formula1_mode", gF1ModeEnabled); prefs.end(); playBeep(1047, 50); drawInAppSetupLayout(); }
        else if (tx >= (startBtnX - 4)) { playBeep(1047, 60); break; }
      }
    }
    wasTouching = touching; delay(25);
  }
  initSprites();
  if (gF1ModeEnabled) drawF1MainStatic();
  else { tft.fillScreen(TFT_BLACK); /* atomic draw without full tft clear */ displaySSIDAndWhen(); drawWhere(false); if (gWeatherEnabled) { extern void drawWeatherBadge(); drawWeatherBadge(); } }
}

#ifdef BOARD_WAVESHARE_43C
extern bool gF1ModeEnabled;
extern void drawF1RoundPanel();
extern void openIssTrackerScreen();
extern void openPlanetsTrackerScreen();
extern void openInAppSetup();
extern void startBackgroundWeatherFetch();
extern void drawWeatherBadge();
extern void drawHourlyForecastBar();
extern void drawWeatherDetailPopup();
extern uint8_t gBacklightMode;
extern uint8_t currentBacklightLevel;
extern bool gRainAsPercent;
extern bool gWeatherEnabled;
extern bool inDimClockMode;
extern TFT_eSprite countdownFgSprite;
extern void fillSpriteWithMaldivesSlice(TFT_eSprite &spr, int16_t startY, int16_t sliceH);
extern void displaySSIDAndWhen();
extern void drawWhere(bool forceRedraw);

volatile bool gAbortActiveSubScreen = false;

// -----------------------------------------------------------------------------
// 1. FULL-SCREEN 800x480 PSRAM FRAME COMPOSITOR (ZERO FLICKER / ZERO TEARING)
// -----------------------------------------------------------------------------
static TFT_eSprite sComp(&tft);
static bool sCompReady = false;

static bool ensureCompositor()
{
    if (sCompReady && sComp.width() == 800 && sComp.height() == 480) return true;
    sComp.deleteSprite();
    sComp.setColorDepth(16);
    sComp.setColorDepth(16); if (sComp.createSprite(800, 480) == nullptr) {
        Serial.println("[WS-COMP] Failed to allocate 800x480 PSRAM compositor!");
        sCompReady = false;
        return false;
    }
    sCompReady = true;
    return true;
}

// Per-pixel alpha blend helper on RGB565 buffer inside sComp
static inline uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha)
{
    if (alpha == 0) return bg;
    if (alpha == 255) return fg;
    uint32_t inv = 255 - alpha;
    uint32_t r = (((bg >> 11) & 0x1F) * inv + ((fg >> 11) & 0x1F) * alpha) >> 8;
    uint32_t g = (((bg >> 5)  & 0x3F) * inv + ((fg >> 5)  & 0x3F) * alpha) >> 8;
    uint32_t b = (( bg        & 0x1F) * inv + ( fg        & 0x1F) * alpha) >> 8;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

// Frosted glass rounded rectangle over live background pixels inside sComp
static bool gWaveshareChromeDirty = true;
extern void drawWeatherDetailPopup();


// -----------------------------------------------------------------------------
// 2. ANIMATED DOCK & CONTROL CENTER STATE
// -----------------------------------------------------------------------------
bool gWsTopMenuOpen = false;
bool gWsDockVisible = false;
bool gWsDockTargetOpen = false;


static uint32_t gWsDockShowMs = 0;
static constexpr uint32_t WS_DOCK_ANIM_MS = 200;





void wakeWaveshareDock() {
    gWsDockVisible = true;
    gWsDockTargetOpen = true;
    gWsDockShowMs = millis();
    gWaveshareChromeDirty = true;
    startWaveshareDockAnim(true);
}

void closeWaveshareDock() {
    gWsDockTargetOpen = false;
    startWaveshareDockAnim(false);
}

void tickWaveshareDockAutoHide(bool isArrived)
{
    (void)isArrived;
    uint32_t now = millis();

    // Auto-hide dock after 7.5s of inactivity
    if (gWsDockTargetOpen && gWsDockShowMs > 0 && (now - gWsDockShowMs) > 7500UL) {
        closeWaveshareDock();
    }

    if (stepWaveshareDockAnim()) {
        gWaveshareChromeDirty = true;
        if (!gWsDockTargetOpen && gWsDockAnim <= 0.01f) {
            gWsDockVisible = false;
        }
    }
}

static void drawDockIcon(TFT_eSprite &spr, int idx, int cx, int cy)
{
    switch (idx) {
        case 0: { // Holiday
            spr.fillCircle(cx - 5, cy - 4, 7, 0xFFE0);
            spr.fillRoundRect(cx - 16, cy + 5, 32, 6, 3, 0x07FF);
            spr.drawLine(cx + 5, cy + 5, cx + 8, cy - 6, 0x07E0);
            spr.drawLine(cx + 8, cy - 6, cx + 2, cy - 9, 0x07E0);
            spr.drawLine(cx + 8, cy - 6, cx + 14, cy - 8, 0x07E0);
            break;
        }
        case 1: { // Formula 1
            spr.fillRoundRect(cx - 18, cy - 11, 36, 22, 6, 0xF800);
            spr.drawRoundRect(cx - 18, cy - 11, 36, 22, 6, TFT_WHITE);
            spr.setTextDatum(MC_DATUM);
            spr.setTextColor(TFT_WHITE, 0xF800);
            spr.drawString("F1", cx, cy + 1, 2);
            break;
        }
        case 2: { // ISS
            spr.fillRect(cx - 16, cy - 8, 9, 16, 0x05FF);
            spr.fillRect(cx + 7,  cy - 8, 9, 16, 0x05FF);
            spr.drawFastHLine(cx - 16, cy, 32, TFT_WHITE);
            spr.fillRoundRect(cx - 4, cy - 5, 8, 10, 2, TFT_WHITE);
            break;
        }
        case 3: { // Sky / Planets
            spr.fillCircle(cx, cy, 8, 0xFD20);
            spr.drawEllipse(cx, cy, 17, 5, 0xFFE0);
            break;
        }
        case 4: { // Rain Radar / Weather Details
            spr.fillCircle(cx - 5, cy - 2, 7, TFT_WHITE);
            spr.fillCircle(cx + 4, cy - 3, 8, TFT_WHITE);
            spr.fillRoundRect(cx - 13, cy - 2, 26, 9, 4, TFT_WHITE);
            spr.drawLine(cx - 6, cy + 9, cx - 8, cy + 14, 0x07FF);
            spr.drawLine(cx + 1, cy + 9, cx - 1, cy + 14, 0x07FF);
            spr.drawLine(cx + 8, cy + 9, cx + 6, cy + 14, 0x07FF);
            break;
        }
        case 5: { // Settings
            spr.drawCircle(cx, cy, 9, TFT_WHITE);
            spr.drawCircle(cx, cy, 4, TFT_WHITE);
            for (int a = 0; a < 360; a += 45) {
                float rad = a * 0.0174533f;
                int x1 = cx + (int)lroundf(cosf(rad) * 9.0f);
                int y1 = cy + (int)lroundf(sinf(rad) * 9.0f);
                int x2 = cx + (int)lroundf(cosf(rad) * 13.0f);
                int y2 = cy + (int)lroundf(sinf(rad) * 13.0f);
                spr.drawLine(x1, y1, x2, y2, TFT_WHITE);
            }
            break;
        }
    }
}

void drawFrostedGlassPill(TFT_eSprite &spr, int16_t x, int16_t y, int16_t w, int16_t h,
                          int16_t r, uint16_t tintColor, uint8_t alpha,
                          uint16_t borderColor, bool doubleRim)
{
    int16_t sw = spr.width();
    int16_t sh = spr.height();
    int32_t r2 = r * r;

    for (int16_t dy = 0; dy < h; dy++) {
        int16_t py = y + dy;
        if (py < 0 || py >= sh) continue;
        int16_t inset = 0;
        if (dy < r) {
            int32_t cy = r - dy;
            inset = r - (int16_t)sqrtf((float)(r2 - cy * cy));
        } else if (dy >= h - r) {
            int32_t cy = dy - (h - r - 1);
            inset = r - (int16_t)sqrtf((float)(r2 - cy * cy));
        }
        int16_t x0 = max((int16_t)0, (int16_t)(x + inset));
        int16_t x1 = min((int16_t)(sw - 1), (int16_t)(x + w - 1 - inset));
        for (int16_t px = x0; px <= x1; px++) {
            uint16_t bg = spr.readPixel(px, py);
            spr.drawPixel(px, py, tft.alphaBlend(alpha, tintColor, bg));
        }
    }

    spr.drawRoundRect(x, y, w, h, r, borderColor);
    if (doubleRim && r > 2) {
        spr.drawRoundRect(x + 1, y + 1, w - 2, h - 2, r - 1, 0x7BEF);
    }
}
void drawWaveshareTopAndBottomChrome();
void renderWaveshareHomeComposited(bool fullAnimStep)
{
    if (inDimClockMode) {
        tft.fillScreen(TFT_BLACK);
        time_t now = time(nullptr);
        struct tm ti;
        localtime_r(&now, &ti);
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", ti.tm_hour, ti.tm_min, ti.tm_sec);
        tft.setTextDatum(MC_DATUM);
        tft.setTextColor(0x7BEF, TFT_BLACK);
        tft.drawString(buf, 400, 240, 8);
        tft.setTextDatum(TL_DATUM);
        return;
    }

    time_t nowUtc = time(nullptr);
    struct tm localTm = {};
    getLocalTime(&localTm, 10);
    time_t rawLocal = mktime(&localTm);
    bool isArrived = (getHolidayState(nowUtc) == HOLIDAY_ACTIVE);

    if (!fullAnimStep) {
        if (gF1ModeEnabled) {
            drawF1MainStatic();
        } else {
            drawStaticBackgroundImage();
            displaySSIDAndWhen();
            drawWhere(isArrived);
        }
    } else if (!gF1ModeEnabled) {
        // Smooth layout compression during dock slide without full-screen clear flash
        int16_t hdrTop = TOP_BAR_H;
        int16_t hdrH   = 82;
        if (countdownFgSprite.width() == SCREEN_W && countdownFgSprite.height() >= hdrH) {
            fillSpriteWithMaldivesSlice(countdownFgSprite, hdrTop, hdrH);
            countdownFgSprite.pushSprite(0, hdrTop, 0, 0, SCREEN_W, hdrH);
        }
        drawWhere(isArrived);

        int16_t cdClearY = 250;
        int16_t cdClearH = 112;
        if (countdownFgSprite.width() == SCREEN_W && countdownFgSprite.height() >= cdClearH) {
            fillSpriteWithMaldivesSlice(countdownFgSprite, cdClearY, cdClearH);
            countdownFgSprite.pushSprite(0, cdClearY, 0, 0, SCREEN_W, cdClearH);
        }
    }

    if (!gF1ModeEnabled) {
        if (gWeatherEnabled) drawHourlyForecastBar();
        time_t depUtc = getDepartureUtcEpoch();
        double diffSecs = (depUtc > 0) ? difftime(depUtc, nowUtc) : difftime(rawhol, rawLocal);
        if (diffSecs < 0 || isArrived) diffSecs = 0;
        int totalSecs = (int)ceil(diffSecs);
        drawCountdownLeft(totalSecs / 86400, (totalSecs % 86400) / 3600, (totalSecs % 3600) / 60, totalSecs % 60, true, isArrived, rawLocal);
    } else if (!fullAnimStep) {
        drawF1RoundPanel();
    }

    drawWaveshareTopAndBottomChrome();
}



// ============================================================================
// Waveshare Top Control Center & Bottom Dock Chrome (External Linkage)
// ============================================================================
void drawWaveshareTopAndBottomChrome()
{
    if (inDimClockMode) return;

    static bool sDockBgRestored = true;

    // A. Bottom Drag Handle & Clean Background Restoration when dock is hidden
    if (!gWsDockVisible && !gWsTopMenuOpen && gWsDockAnim <= 0.01f) {
        if (!sDockBgRestored) {
            TFT_eSprite restoreSpr(&tft);
            restoreSpr.setColorDepth(16);
            if (restoreSpr.createSprite(800, 108) != nullptr) {
                if (gF1ModeEnabled) {
                    restoreSpr.fillSprite(0x0841);
                } else {
                    fillSpriteWithMaldivesSlice(restoreSpr, 372, 108);
                }
                restoreSpr.pushSprite(&tft, 0, 372);
                restoreSpr.deleteSprite();
            }
            sDockBgRestored = true;
        }
        tft.fillRoundRect(368, 468, 64, 5, 2, 0xCE79);
        return;
    }

    sDockBgRestored = false;

    // B. Animated macOS Translucent Frosted Glass Dock (Y=480 -> Y=384)
    int16_t dockW = 756;
    int16_t dockH = 84;
    int16_t dockX = (800 - dockW) / 2;
    int16_t dockY = (int16_t)lroundf(480.0f - (96.0f * gWsDockAnim));

    TFT_eSprite dockSpr(&tft);
    dockSpr.setColorDepth(16);
    if (dockSpr.createSprite(dockW, dockH) != nullptr) {
        if (gF1ModeEnabled) {
            dockSpr.fillSprite(0x0841);
        } else {
            fillSpriteWithMaldivesSlice(dockSpr, dockY, dockH);
        }

        drawFrostedGlassPill(dockSpr, 0, 0, dockW, dockH, 22, 0x18E3, 152, 0xDEFB, true);

        const char *labels[6] = {"Holiday", "Formula 1", "ISS", "Sky", "Markets", "Settings"};
        int16_t padX = 14;
        int16_t gapX = 10;
        int16_t tileW = (dockW - (padX * 2) - (gapX * 5)) / 6;
        int16_t tileH = 68;
        int16_t tileY = 8;

        for (int i = 0; i < 6; i++) {
            int16_t tx = padX + i * (tileW + gapX);
            bool isActive = ((i == 0 && !gF1ModeEnabled) || (i == 1 && gF1ModeEnabled));

            uint16_t tileTint   = isActive ? 0x1A68 : 0x2124;
            uint8_t  tileAlpha  = isActive ? 185    : 120;
            uint16_t tileBorder = isActive ? 0x07FF : 0x6B6D;
            drawFrostedGlassPill(dockSpr, tx, tileY, tileW, tileH, 15, tileTint, tileAlpha, tileBorder, false);
            if (isActive) {
                dockSpr.drawRoundRect(tx + 1, tileY + 1, tileW - 2, tileH - 2, 14, 0x07FF);
            }

            drawDockIcon(dockSpr, i, tx + (tileW / 2), tileY + 23);

            dockSpr.setTextDatum(BC_DATUM);
            dockSpr.setTextColor(TFT_WHITE);
            dockSpr.drawString(labels[i], tx + (tileW / 2), tileY + tileH - 6, 2);
        }

        dockSpr.pushSprite(&tft, dockX, dockY);
        dockSpr.deleteSprite();
    }

    // C. Top Control Center Pull-Down Sheet
    if (gWsTopMenuOpen) {
        int16_t ccW = 460;
        int16_t ccH = 176;
        int16_t ccX = (800 - ccW) / 2;
        int16_t ccY = 48;

        TFT_eSprite ccSpr(&tft);
        ccSpr.setColorDepth(16);
        if (ccSpr.createSprite(ccW, ccH) != nullptr) {
            if (gF1ModeEnabled) {
                ccSpr.fillSprite(0x0841);
            } else {
                fillSpriteWithMaldivesSlice(ccSpr, ccY, ccH);
            }
            drawFrostedGlassPill(ccSpr, 0, 0, ccW, ccH, 20, 0x10A3, 195, 0x07FF, true);

            ccSpr.setTextDatum(TC_DATUM);
            ccSpr.setTextColor(TFT_WHITE);
            ccSpr.drawString("Control Center", ccW / 2, 12, 4);

            const char *btnLabels[4] = {"Dim Clock", "Refresh", "Rain %", "Setup / WiFi"};
            for (int b = 0; b < 4; b++) {
                int16_t bx = 22 + (b % 2) * 214;
                int16_t by = 52 + (b / 2) * 56;
                drawFrostedGlassPill(ccSpr, bx, by, 202, 46, 12, 0x2124, 170, 0x8410, false);
                ccSpr.setTextDatum(MC_DATUM);
                ccSpr.setTextColor(TFT_WHITE);
                ccSpr.drawString(btnLabels[b], bx + 101, by + 23, 2);
            }

            ccSpr.pushSprite(&tft, ccX, ccY);
            ccSpr.deleteSprite();
        }
    }
}
bool handleWaveshareTopAndDockTouch(uint16_t tx, uint16_t ty)
{
    // A. Control Center open: handle button taps or light-dismiss on any outside tap
    if (gWsTopMenuOpen) {
        int16_t ccW = 460, ccH = 176, ccX = (800 - ccW) / 2, ccY = 46;
        if (tx >= ccX && tx <= ccX + ccW && ty >= ccY && ty <= ccY + ccH) {
            int col = (tx - ccX < ccW / 2) ? 0 : 1;
            int row = (ty - ccY < 106) ? 0 : 1;
            int idx = row * 2 + col;
            gWsTopMenuOpen = false;
            gWaveshareChromeDirty = true;

            if (idx == 0) {
                inDimClockMode = true;
                renderWaveshareHomeComposited(false);
            } else if (idx == 1) {
                startBackgroundWeatherFetch();
                if (gF1ModeEnabled) startBackgroundF1Fetch(true);
                renderWaveshareHomeComposited(false);
            } else if (idx == 2) {
                gRainAsPercent = !gRainAsPercent;
                extern void invalidateWeatherRibbonCache();
                invalidateWeatherRibbonCache();
                renderWaveshareHomeComposited(false);
            } else if (idx == 3) {
                gAbortActiveSubScreen = true;
                openInAppSetup();
                renderWaveshareHomeComposited(false);
            }
            return true;
        }
        gWsTopMenuOpen = false;
        gWaveshareChromeDirty = true;
        drawWaveshareTopAndBottomChrome();
        return true;
    }

    // B. Bottom Dock visible: taps inside dock launch items; ANY tap outside dock just hides it
    if (gWsDockVisible || gWsDockAnim > 0.05f) {
        if (ty < 372) {
            closeWaveshareDock();
            gWaveshareChromeDirty = true;
            return true;
        }

        gWsDockShowMs = millis();
        int16_t dockW = 756;
        int16_t dockX = (800 - dockW) / 2;
        if (tx >= dockX && tx <= dockX + dockW) {
            int idx = (tx - dockX) / (dockW / 6);
            if (idx < 0) idx = 0;
            if (idx > 5) idx = 5;

            if (idx == 0) {
                gAbortActiveSubScreen = true;
                gF1ModeEnabled = false;
                closeWaveshareDock();
                renderWaveshareHomeComposited(false);
            } else if (idx == 1) {
                gAbortActiveSubScreen = true;
                gF1ModeEnabled = true;
                startBackgroundF1Fetch(true);
                closeWaveshareDock();
                renderWaveshareHomeComposited(false);
            } else if (idx == 2) {
                gWsDockVisible = false;
                gWsDockTargetOpen = false;
                gWsDockAnim = 0.0f;
                openIssTrackerScreen();
                renderWaveshareHomeComposited(false);
            } else if (idx == 3) {
                gWsDockVisible = false;
                gWsDockTargetOpen = false;
                gWsDockAnim = 0.0f;
                openPlanetsTrackerScreen();
                renderWaveshareHomeComposited(false);
            } else if (idx == 4) {
                gWsDockVisible = false;
                gWsDockTargetOpen = false;
                gWsDockAnim = 0.0f;
                openMarketsScreen();
                renderWaveshareHomeComposited(false);
            } else if (idx == 5) {
                gWsDockVisible = false;
                gWsDockTargetOpen = false;
                gWsDockAnim = 0.0f;
                openInAppSetup();
                renderWaveshareHomeComposited(false);
            }
            return true;
        }
        closeWaveshareDock();
        return true;
    }

    return false;
}

#endif // BOARD_WAVESHARE_43C

#endif

