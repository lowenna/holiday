@echo off
setlocal

if /I "%~1"=="ota" (
    set "PIO_ENV=az-delivery-devkit-v4-ota"
) else if /I "%~1"=="com" (
    set "PIO_ENV=az-delivery-devkit-v4-com3"
) else (
    echo [ERROR] Invalid or missing upload target: "%~1"
    echo Usage: %~nx0 ^<ota ^| com^>
    exit /b 1
)

echo Building and uploading via %PIO_ENV%...
pio run -e %PIO_ENV% -t upload
if errorlevel 1 (
    echo [ERROR] PlatformIO upload failed for %PIO_ENV%.
    exit /b 1
)

echo [OK] Publish complete (%PIO_ENV%).
exit /b 0
