@echo off
setlocal

set "BOARD_ARG=%~1"
set "MODE_ARG=%~2"

:: Backward-compatible single-argument call: upload.cmd com | upload.cmd ota
if "%MODE_ARG%"=="" (
    set "MODE_ARG=%BOARD_ARG%"
    set "BOARD_ARG=az"
)

if /I "%BOARD_ARG%"=="az" (
    set "ENV_PREFIX=az-delivery-devkit-v4"
) else if /I "%BOARD_ARG%"=="ws" (
    set "ENV_PREFIX=waveshare-43c"
) else (
    echo [ERROR] Unknown board "%BOARD_ARG%". Use "az" or "ws".
    echo Usage: %~nx0 [az ^| ws] ^<com ^| ota^>
    exit /b 1
)

if /I "%MODE_ARG%"=="ota" (
    set "PIO_ENV=%ENV_PREFIX%-ota"
) else if /I "%MODE_ARG%"=="com" (
    set "PIO_ENV=%ENV_PREFIX%-usb"
    if /I "%BOARD_ARG%"=="az" set "PIO_ENV=%ENV_PREFIX%-com3"
) else (
    echo [ERROR] Unknown upload mode "%MODE_ARG%". Use "com" or "ota".
    echo Usage: %~nx0 [az ^| ws] ^<com ^| ota^>
    exit /b 1
)

echo Building and uploading via %PIO_ENV%...
pio run -e %PIO_ENV% -t upload
if errorlevel 1 (
    echo [ERROR] PlatformIO upload failed for %PIO_ENV%.
    exit /b 1
)

echo [OK] Upload complete (%PIO_ENV%).
exit /b 0
