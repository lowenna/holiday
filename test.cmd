@echo off
setlocal
cd /d "%~dp0"

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
"$ErrorActionPreference='Stop';" ^
"$enc = New-Object System.Text.UTF8Encoding $false;" ^
"function Patch($p, $old, $new) {" ^
"  if (-not (Test-Path $p)) { throw \"File not found: $p\" }" ^
"  $t = [IO.File]::ReadAllText($p);" ^
"  $norm = $t -replace '\r\n', \"`n\";" ^
"  $o = $old -replace '\r\n', \"`n\";" ^
"  $n = $new -replace '\r\n', \"`n\";" ^
"  if (-not $norm.Contains($o)) { throw \"Pattern not found in $p\" }" ^
"  $norm = $norm.Replace($o, $n);" ^
"  if ($t.Contains(\"`r`n\")) { $norm = $norm -replace \"`n\", \"`r`n\" }" ^
"  [IO.File]::WriteAllText($p, $norm, $enc);" ^
"  Write-Host \"[OK] Patched $p\";" ^
"}" ^
^
"Patch 'src\ota_updater.cpp' '        if (hdrGot == sizeof(hdrBuf) && !isValidChipFirmwareHeader(hdrBuf, sizeof(hdrBuf)))`n        {`n          Serial.printf(\"[OTA] Bad header bytes: %02X %02X ... chip=%02X%02X\n\", hdrBuf[0], hdrBuf[1], hdrBuf[13], hdrBuf[12]);`n          Update.abort();`n          http.end();`n          showScreenError(\"OTA FAILED\", \"Rejected cloud binary: wrong ESP32 chip_id\", true, 3000);`n          otaServer.begin();`n          return;`n        }`n      }`n      if (Update.write(buf.data(), (size_t)r) != (size_t)r)`n      {`n        Update.abort();`n        http.end();`n        showScreenError(\"OTA FAILED\", \"Flash write error during download.\", true, 3000);`n        otaServer.begin();`n        return;`n      }' '        if (hdrGot == sizeof(hdrBuf) && !isValidChipFirmwareHeader(hdrBuf, sizeof(hdrBuf)))`n        {`n          Serial.printf(\"[OTA] Bad header bytes: %02X %02X ... chip=%02X%02X\n\", hdrBuf[0], hdrBuf[1], hdrBuf[13], hdrBuf[12]);`n          Update.abort();`n          http.end();`n          otaInProgress = false;`n          otaServer.begin();`n          loadCustomBgFromFlash();`n          initSprites();`n          showScreenError(\"OTA FAILED\", \"Rejected cloud binary: wrong ESP32 chip_id\", true, 3000);`n          return;`n        }`n      }`n      if (Update.write(buf.data(), (size_t)r) != (size_t)r)`n      {`n        Update.abort();`n        http.end();`n        otaInProgress = false;`n        otaServer.begin();`n        loadCustomBgFromFlash();`n        initSprites();`n        showScreenError(\"OTA FAILED\", \"Flash write error during download.\", true, 3000);`n        return;`n      }';" ^
^
"Patch 'src\iss.cpp' '  if (lat > 35.0f && lat < 71.0f && lon > -11.0f && lon < 40.0f)`n    gIss.overRegion = \"Europe\";`n  else if (lat > 15.0f && lat < 72.0f && lon > -168.0f && lon < -52.0f)`n    gIss.overRegion = \"North America\";`n  else if (lat > -56.0f && lat < 13.0f && lon > -82.0f && lon < -34.0f)`n    gIss.overRegion = \"South America\";`n  else if (lat > -35.0f && lat < 37.0f && lon > -18.0f && lon < 52.0f)`n    gIss.overRegion = \"Africa\";`n  else if (lat > 5.0f && lat < 75.0f && lon >= 40.0f && lon < 180.0f)`n    gIss.overRegion = \"Asia\";`n  else if (lat > -48.0f && lat < -10.0f && lon > 110.0f && lon < 180.0f)`n    gIss.overRegion = \"Australia\";`n  else if (lat > -40.0f && lat < 25.0f && lon > 40.0f && lon < 115.0f)`n    gIss.overRegion = \"Indian Ocean\";`n  else if (lon > -70.0f && lon < 20.0f)`n    gIss.overRegion = \"Atlantic Ocean\";`n  else`n    gIss.overRegion = \"Pacific Ocean\";`n`n  return true;' '  return true;';" ^
^
"Patch 'src\weather.cpp' '    // 3. Centered Current Temp (with crisp degree circle) & Condition Summary`n    String condOnly = weatherCondStr;`n    if (condOnly.startsWith(\"C \"))`n    {`n        condOnly = condOnly.substring(2);`n    }`n`n    int tempW = tft.textWidth(weatherTempStr, fnt);`n    String suffixStr = \"C  \" + condOnly;`n    int sufW = tft.textWidth(suffixStr, fnt);`n    int degGap = big ? 10 : 6;`n    int totalW = tempW + degGap + sufW;`n    int startX = popX + ((popW - totalW) / 2);`n    int sumY = popY + (big ? 78 : 41);`n`n    tft.setTextDatum(ML_DATUM);`n    tft.setTextColor(TFT_GOLD, WX_CARD);`n    tft.drawString(weatherTempStr, startX, sumY, fnt);' '    // 3. Centered Current Temp (with crisp degree circle) & Condition Summary`n    String snapTemp, snapCond;`n    taskENTER_CRITICAL(&gWeatherMux);`n    snapTemp = weatherTempStr;`n    snapCond = weatherCondStr;`n    taskEXIT_CRITICAL(&gWeatherMux);`n`n    String condOnly = snapCond;`n    if (condOnly.startsWith(\"C \"))`n    {`n        condOnly = condOnly.substring(2);`n    }`n`n    int tempW = tft.textWidth(snapTemp, fnt);`n    String suffixStr = \"C  \" + condOnly;`n    int sufW = tft.textWidth(suffixStr, fnt);`n    int degGap = big ? 10 : 6;`n    int totalW = tempW + degGap + sufW;`n    int startX = popX + ((popW - totalW) / 2);`n    int sumY = popY + (big ? 78 : 41);`n`n    tft.setTextDatum(ML_DATUM);`n    tft.setTextColor(TFT_GOLD, WX_CARD);`n    tft.drawString(snapTemp, startX, sumY, fnt);';" ^
^
"Patch 'src\web_portal.cpp' 'static volatile bool gScreenCaptureBusy = false;' 'static volatile bool gScreenCaptureBusy = false;`nstatic bool gBgUploadOk = false;';" ^
^
"Patch 'src\web_portal.cpp' 'static void handleBgUpload()`n{`n  static File bgFile;`n  static bool bgOk = false;`n  HTTPUpload &up = otaServer.upload();`n  if (up.status == UPLOAD_FILE_START)`n  {`n    bgOk = false;`n    if (LittleFS.begin(true)) { bgFile = LittleFS.open(\"/bg.jpg\", \"w\"); bgOk = (bool)bgFile; }`n  }`n  else if (up.status == UPLOAD_FILE_WRITE && bgOk && bgFile)`n  {`n    if (bgFile.write(up.buf, up.currentSize) != up.currentSize) bgOk = false;`n  }`n  else if (up.status == UPLOAD_FILE_END)`n  {`n    if (bgFile) bgFile.close();`n    if (!bgOk || up.totalSize < 512 || up.totalSize > MAX_BG_BYTES) LittleFS.remove(\"/bg.jpg\");`n  }`n  else if (up.status == UPLOAD_FILE_ABORTED)`n  {`n    if (bgFile) bgFile.close();`n    LittleFS.remove(\"/bg.jpg\");`n  }`n}' 'static void handleBgUpload()`n{`n  static File bgFile;`n  HTTPUpload &up = otaServer.upload();`n  if (up.status == UPLOAD_FILE_START)`n  {`n    gBgUploadOk = false;`n    if (LittleFS.begin(true)) { bgFile = LittleFS.open(\"/bg.jpg\", \"w\"); gBgUploadOk = (bool)bgFile; }`n  }`n  else if (up.status == UPLOAD_FILE_WRITE && gBgUploadOk && bgFile)`n  {`n    if (up.totalSize + up.currentSize > MAX_BG_BYTES || bgFile.write(up.buf, up.currentSize) != up.currentSize) gBgUploadOk = false;`n  }`n  else if (up.status == UPLOAD_FILE_END)`n  {`n    if (bgFile) bgFile.close();`n    if (!gBgUploadOk || up.totalSize < 512 || up.totalSize > MAX_BG_BYTES) { gBgUploadOk = false; LittleFS.remove(\"/bg.jpg\"); }`n  }`n  else if (up.status == UPLOAD_FILE_ABORTED)`n  {`n    gBgUploadOk = false;`n    if (bgFile) bgFile.close();`n    LittleFS.remove(\"/bg.jpg\");`n  }`n}';" ^
^
"Patch 'src\web_portal.cpp' '  otaServer.on(\"/uploadbg\", HTTP_POST, []() { otaServer.send(200, \"text/plain\", \"OK\"); }, handleBgUpload);' '  otaServer.on(\"/uploadbg\", HTTP_POST, []() { otaServer.send(gBgUploadOk ? 200 : 400, \"text/plain\", gBgUploadOk ? \"OK\" : \"Invalid image\"); }, handleBgUpload);';" ^
^
"Patch 'src\f1.cpp' '    F1RaceResultItem *resSnap = new F1RaceResultItem[MAX_F1_RESULTS]();' '    static F1RaceResultItem resSnap[MAX_F1_RESULTS];`n    memset(resSnap, 0, sizeof(resSnap));';" ^
"Patch 'src\f1.cpp' '      delete[] resSnap;' '';" ^
"Patch 'src\f1.cpp' '    delete[] resSnap;' '';" ^
"Patch 'src\f1.cpp' '    F1RaceCalendarItem *snap = new F1RaceCalendarItem[MAX_F1_CALENDAR]();`n    if (!snap)`n      return;' '    static F1RaceCalendarItem snap[MAX_F1_CALENDAR];`n    memset(snap, 0, sizeof(snap));';" ^
"Patch 'src\f1.cpp' '      delete[] snap;' '';" ^
"Patch 'src\f1.cpp' '    delete[] snap;' '';" ^
^
"Patch 'tools\CountdownTool.Flasher.cs' '                int cmp = string.Compare(aNorm, dNorm, StringComparison.OrdinalIgnoreCase);' '                var pa = aNorm.Split(''.''); var pb = dNorm.Split(''.''); int cmp = 0; for (int i = 0; i < Math.Max(pa.Length, pb.Length); i++) { int va = i < pa.Length && int.TryParse(pa[i], out var x) ? x : 0; int vb = i < pb.Length && int.TryParse(pb[i], out var y) ? y : 0; if (va != vb) { cmp = va.CompareTo(vb); break; } }';" ^
^
"Patch 'tools\CountdownTool.cs' '            wireCardClick(cardWaveshare, () => SelectBoard(\"waveshare-43c\"));`n            wireCardClick(cardAzTouch, () => SelectBoard(\"aztouch\"));`n            wireCardClick(cardUsb, () => SelectConnection(true));`n            wireCardClick(cardWifi, () => SelectConnection(false));' '';" ^
^
"Write-Host '`nAll patches applied cleanly!'"

if errorlevel 1 (
  echo.
  echo [ERROR] Patch failed. Check the error message above.
  pause
  exit /b 1
)

echo.
echo Removing obsolete abc.cmd and patch.cmd...
del /q "%~dp0abc.cmd" >nul 2>&1
del /q "%~dp0patch.cmd" >nul 2>&1

echo.
echo [DONE] Ready to run build.cmd or publish.cmd!
pause
