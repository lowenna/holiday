@echo off
setlocal
cd /d "%~dp0"

set "PIO=%USERPROFILE%\.platformio\penv\Scripts\platformio.exe"
if not exist "%PIO%" set "PIO=pio"

echo ==================================================
echo  Building AZ-Touch (az-delivery-devkit-v4-ota)
echo ==================================================
"%PIO%" run -e az-delivery-devkit-v4-ota
if errorlevel 1 (
    echo [ERROR] AZ-Touch build failed!
    pause
    exit /b 1
)

echo.
echo ==================================================
echo  Building Waveshare 4.3C (waveshare-43c-ota)
echo ==================================================
"%PIO%" run -e waveshare-43c-ota
if errorlevel 1 (
    echo [ERROR] Waveshare 4.3C build failed!
    pause
    exit /b 1
)

echo.
echo ==================================================
echo  Both platforms built successfully!
echo ==================================================
