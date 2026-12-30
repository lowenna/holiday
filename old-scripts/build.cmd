@echo off
setlocal

set "PIO=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"
if not exist "%PIO%" set "PIO=pio"
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyy.MM.dd.HHmm"') do set "FW_VERSION_OVERRIDE=%%i"

echo [1/2] Building AZ-Touch firmware v%FW_VERSION_OVERRIDE% (az-delivery-devkit-v4-ota)...
"%PIO%" run -d "%~dp0." -e az-delivery-devkit-v4-ota
if errorlevel 1 (
  echo [ERROR] AZ-Touch build failed!
  exit /b 1
)

echo [2/2] Building Waveshare 4.3C firmware (waveshare-43c-ota)...
"%PIO%" run -d "%~dp0." -e waveshare-43c-ota
if errorlevel 1 (
  echo [ERROR] Waveshare 4.3C build failed!
  exit /b 1
)

echo [OK] Both targets compiled successfully!
exit /b 0