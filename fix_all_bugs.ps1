$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot
$enc = New-Object System.Text.UTF8Encoding $false

function Patch($p, $old, $new) {
    if (-not (Test-Path $p)) { throw "File not found: $p" }
    $t = [IO.File]::ReadAllText($p)
    $norm = $t -replace '\r\n', "`n"
    $o = $old -replace '\r\n', "`n"
    $n = $new -replace '\r\n', "`n"
    if (-not $norm.Contains($o)) { throw "Pattern not found in $p" }
    $norm = $norm.Replace($o, $n)
    if ($t.Contains("`r`n")) { $norm = $norm -replace "`n", "`r`n" }
    [IO.File]::WriteAllText($p, $norm, $enc)
    Write-Host "[OK] Patched $p" -ForegroundColor Green
}

# 1. src\ota_updater.cpp: Reset otaInProgress and restore sprites/bg on cloud OTA failure
Patch 'src\ota_updater.cpp' @'
        if (hdrGot == sizeof(hdrBuf) && !isValidChipFirmwareHeader(hdrBuf, sizeof(hdrBuf)))
        {
          Serial.printf("[OTA] Bad header bytes: %02X %02X ... chip=%02X%02X\n", hdrBuf[0], hdrBuf[1], hdrBuf[13], hdrBuf[12]);
          Update.abort();
          http.end();
          showScreenError("OTA FAILED", "Rejected cloud binary: wrong ESP32 chip_id", true, 3000);
          otaServer.begin();
          return;
        }
      }
      if (Update.write(buf.data(), (size_t)r) != (size_t)r)
      {
        Update.abort();
        http.end();
        showScreenError("OTA FAILED", "Flash write error during download.", true, 3000);
        otaServer.begin();
        return;
      }
'@ @'
        if (hdrGot == sizeof(hdrBuf) && !isValidChipFirmwareHeader(hdrBuf, sizeof(hdrBuf)))
        {
          Serial.printf("[OTA] Bad header bytes: %02X %02X ... chip=%02X%02X\n", hdrBuf[0], hdrBuf[1], hdrBuf[13], hdrBuf[12]);
          Update.abort();
          http.end();
          otaInProgress = false;
          otaServer.begin();
          loadCustomBgFromFlash();
          initSprites();
          showScreenError("OTA FAILED", "Rejected cloud binary: wrong ESP32 chip_id", true, 3000);
          return;
        }
      }
      if (Update.write(buf.data(), (size_t)r) != (size_t)r)
      {
        Update.abort();
        http.end();
        otaInProgress = false;
        otaServer.begin();
        loadCustomBgFromFlash();
        initSprites();
        showScreenError("OTA FAILED", "Flash write error during download.", true, 3000);
        return;
      }
'@

# 2. src\iss.cpp: Remove unlocked gIss.overRegion write outside critical section
Patch 'src\iss.cpp' @'
  if (lat > 35.0f && lat < 71.0f && lon > -11.0f && lon < 40.0f)
    gIss.overRegion = "Europe";
  else if (lat > 15.0f && lat < 72.0f && lon > -168.0f && lon < -52.0f)
    gIss.overRegion = "North America";
  else if (lat > -56.0f && lat < 13.0f && lon > -82.0f && lon < -34.0f)
    gIss.overRegion = "South America";
  else if (lat > -35.0f && lat < 37.0f && lon > -18.0f && lon < 52.0f)
    gIss.overRegion = "Africa";
  else if (lat > 5.0f && lat < 75.0f && lon >= 40.0f && lon < 180.0f)
    gIss.overRegion = "Asia";
  else if (lat > -48.0f && lat < -10.0f && lon > 110.0f && lon < 180.0f)
    gIss.overRegion = "Australia";
  else if (lat > -40.0f && lat < 25.0f && lon > 40.0f && lon < 115.0f)
    gIss.overRegion = "Indian Ocean";
  else if (lon > -70.0f && lon < 20.0f)
    gIss.overRegion = "Atlantic Ocean";
  else
    gIss.overRegion = "Pacific Ocean";

  return true;
'@ @'
  return true;
'@

# 3. src\weather.cpp: Snapshot weatherTempStr & weatherCondStr under gWeatherMux
Patch 'src\weather.cpp' @'
    // 3. Centered Current Temp (with crisp degree circle) & Condition Summary
    String condOnly = weatherCondStr;
    if (condOnly.startsWith("C "))
    {
        condOnly = condOnly.substring(2);
    }

    int tempW = tft.textWidth(weatherTempStr, fnt);
    String suffixStr = "C  " + condOnly;
    int sufW = tft.textWidth(suffixStr, fnt);
    int degGap = big ? 10 : 6;
    int totalW = tempW + degGap + sufW;
    int startX = popX + ((popW - totalW) / 2);
    int sumY = popY + (big ? 78 : 41);

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, WX_CARD);
    tft.drawString(weatherTempStr, startX, sumY, fnt);
'@ @'
    // 3. Centered Current Temp (with crisp degree circle) & Condition Summary
    String snapTemp, snapCond;
    taskENTER_CRITICAL(&gWeatherMux);
    snapTemp = weatherTempStr;
    snapCond = weatherCondStr;
    taskEXIT_CRITICAL(&gWeatherMux);

    String condOnly = snapCond;
    if (condOnly.startsWith("C "))
    {
        condOnly = condOnly.substring(2);
    }

    int tempW = tft.textWidth(snapTemp, fnt);
    String suffixStr = "C  " + condOnly;
    int sufW = tft.textWidth(suffixStr, fnt);
    int degGap = big ? 10 : 6;
    int totalW = tempW + degGap + sufW;
    int startX = popX + ((popW - totalW) / 2);
    int sumY = popY + (big ? 78 : 41);

    tft.setTextDatum(ML_DATUM);
    tft.setTextColor(TFT_GOLD, WX_CARD);
    tft.drawString(snapTemp, startX, sumY, fnt);
'@

# 4. src\web_portal.cpp: Return HTTP 400 when /uploadbg fails or exceeds MAX_BG_BYTES
Patch 'src\web_portal.cpp' @'
static volatile bool gScreenCaptureBusy = false;
'@ @'
static volatile bool gScreenCaptureBusy = false;
static bool gBgUploadOk = false;
'@

Patch 'src\web_portal.cpp' @'
static void handleBgUpload()
{
  static File bgFile;
  static bool bgOk = false;
  HTTPUpload &up = otaServer.upload();
  if (up.status == UPLOAD_FILE_START)
  {
    bgOk = false;
    if (LittleFS.begin(true)) { bgFile = LittleFS.open("/bg.jpg", "w"); bgOk = (bool)bgFile; }
  }
  else if (up.status == UPLOAD_FILE_WRITE && bgOk && bgFile)
  {
    if (bgFile.write(up.buf, up.currentSize) != up.currentSize) bgOk = false;
  }
  else if (up.status == UPLOAD_FILE_END)
  {
    if (bgFile) bgFile.close();
    if (!bgOk || up.totalSize < 512 || up.totalSize > MAX_BG_BYTES) LittleFS.remove("/bg.jpg");
  }
  else if (up.status == UPLOAD_FILE_ABORTED)
  {
    if (bgFile) bgFile.close();
    LittleFS.remove("/bg.jpg");
  }
}
'@ @'
static void handleBgUpload()
{
  static File bgFile;
  HTTPUpload &up = otaServer.upload();
  if (up.status == UPLOAD_FILE_START)
  {
    gBgUploadOk = false;
    if (LittleFS.begin(true)) { bgFile = LittleFS.open("/bg.jpg", "w"); gBgUploadOk = (bool)bgFile; }
  }
  else if (up.status == UPLOAD_FILE_WRITE && gBgUploadOk && bgFile)
  {
    if (up.totalSize + up.currentSize > MAX_BG_BYTES || bgFile.write(up.buf, up.currentSize) != up.currentSize) gBgUploadOk = false;
  }
  else if (up.status == UPLOAD_FILE_END)
  {
    if (bgFile) bgFile.close();
    if (!gBgUploadOk || up.totalSize < 512 || up.totalSize > MAX_BG_BYTES) { gBgUploadOk = false; LittleFS.remove("/bg.jpg"); }
  }
  else if (up.status == UPLOAD_FILE_ABORTED)
  {
    gBgUploadOk = false;
    if (bgFile) bgFile.close();
    LittleFS.remove("/bg.jpg");
  }
}
'@

Patch 'src\web_portal.cpp' @'
  otaServer.on("/uploadbg", HTTP_POST, []() { otaServer.send(200, "text/plain", "OK"); }, handleBgUpload);
'@ @'
  otaServer.on("/uploadbg", HTTP_POST, []() { otaServer.send(gBgUploadOk ? 200 : 400, "text/plain", gBgUploadOk ? "OK" : "Invalid image"); }, handleBgUpload);
'@

# 5. src\f1.cpp: Replace dynamic heap allocations in renderF1HubPage with static buffers
Patch 'src\f1.cpp' @'
    F1RaceResultItem *resSnap = new F1RaceResultItem[MAX_F1_RESULTS]();
'@ @'
    static F1RaceResultItem resSnap[MAX_F1_RESULTS];
    memset(resSnap, 0, sizeof(resSnap));
'@

Patch 'src\f1.cpp' @'
    if (resCount == 0)
    {
      delete[] resSnap;
      requestF1RaceResults(ssn, rnd);
'@ @'
    if (resCount == 0)
    {
      requestF1RaceResults(ssn, rnd);
'@

Patch 'src\f1.cpp' @'
      tft.setTextColor(resSnap[idx].points > 0 ? TFT_GOLD : F1_TEXT_MUTED, rowBg);
      tft.drawString(String(resSnap[idx].points) + "p", cardX + cardW - (big ? 18 : 10), ry, hubFnt);
    }

    delete[] resSnap;
  }
'@ @'
      tft.setTextColor(resSnap[idx].points > 0 ? TFT_GOLD : F1_TEXT_MUTED, rowBg);
      tft.drawString(String(resSnap[idx].points) + "p", cardX + cardW - (big ? 18 : 10), ry, hubFnt);
    }
  }
'@

Patch 'src\f1.cpp' @'
    F1RaceCalendarItem *snap = new F1RaceCalendarItem[MAX_F1_CALENDAR]();
    if (!snap)
      return;

    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1CalendarCount;
    for (int i = 0; i < MAX_F1_CALENDAR; i++)
      snap[i] = gF1Calendar[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      delete[] snap;
      tft.setTextDatum(MC_DATUM);
'@ @'
    static F1RaceCalendarItem snap[MAX_F1_CALENDAR];
    memset(snap, 0, sizeof(snap));

    int count = 0;
    taskENTER_CRITICAL(&gF1Mux);
    count = gF1CalendarCount;
    for (int i = 0; i < MAX_F1_CALENDAR; i++)
      snap[i] = gF1Calendar[i];
    taskEXIT_CRITICAL(&gF1Mux);

    if (count == 0)
    {
      tft.setTextDatum(MC_DATUM);
'@

Patch 'src\f1.cpp' @'
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, rowBg);
      tft.drawString(snap[idx].dateShort, cardX + cardW - (big ? 18 : 12), ry, hubFnt);
    }

    delete[] snap;
  }
'@ @'
      tft.setTextDatum(MR_DATUM);
      tft.setTextColor(TFT_GOLD, rowBg);
      tft.drawString(snap[idx].dateShort, cardX + cardW - (big ? 18 : 12), ry, hubFnt);
    }
  }
'@

# 6. tools\CountdownTool.Flasher.cs: Numeric dot-separated version comparison
Patch 'tools\CountdownTool.Flasher.cs' @'
                int cmp = string.Compare(aNorm, dNorm, StringComparison.OrdinalIgnoreCase);
'@ @'
                var pa = aNorm.Split('.'); var pb = dNorm.Split('.'); int cmp = 0;
                for (int i = 0; i < Math.Max(pa.Length, pb.Length); i++) {
                    int va = i < pa.Length && int.TryParse(pa[i], out var x) ? x : 0;
                    int vb = i < pb.Length && int.TryParse(pb[i], out var y) ? y : 0;
                    if (va != vb) { cmp = va.CompareTo(vb); break; }
                }
'@

# 7. tools\CountdownTool.cs: Remove duplicate card click handlers
Patch 'tools\CountdownTool.cs' @'
            wireCardClick(cardWaveshare, () => SelectBoard("waveshare-43c"));
            wireCardClick(cardAzTouch, () => SelectBoard("aztouch"));
            wireCardClick(cardUsb, () => SelectConnection(true));
            wireCardClick(cardWifi, () => SelectConnection(false));
'@ @'
'@

# Remove obsolete patch scripts if present
Remove-Item -Path 'abc.cmd', 'patch.cmd' -ErrorAction SilentlyContinue

Write-Host "`nAll patches applied successfully! Run build.cmd or publish.cmd next." -ForegroundColor Cyan
