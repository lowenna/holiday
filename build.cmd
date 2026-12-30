@echo off
setlocal

set "PIO=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"
if not exist "%PIO%" set "PIO=pio"
for /f %%i in ('powershell -NoProfile -Command "Get-Date -Format yyyy.MM.dd.HHmm"') do set "FW_VERSION_OVERRIDE=%%i"

echo [1/3] Building AZ-Touch firmware v%FW_VERSION_OVERRIDE% (az-delivery-devkit-v4-ota)...
"%PIO%" run -d "%~dp0." -e az-delivery-devkit-v4-ota
if errorlevel 1 (
  echo [ERROR] AZ-Touch build failed!
  exit /b 1
)

echo [2/3] Building Waveshare 4.3C firmware (waveshare-43c-ota)...
"%PIO%" run -d "%~dp0." -e waveshare-43c-ota
if errorlevel 1 (
  echo [ERROR] Waveshare 4.3C build failed!
  exit /b 1
)

echo [3/3] Building countdown-tool.exe...
call "%~dp0tools\build_tool.cmd"
if errorlevel 1 (
  echo [ERROR] countdown-tool.exe build failed!
  exit /b 1
)

echo [OK] All targets compiled successfully!
exit /b 0