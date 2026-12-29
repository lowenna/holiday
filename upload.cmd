@echo off
setlocal

set "TARGET=%~1"
set "MODE=%~2"
set "PORT=%~3"

if /I "%MODE:~0,3%"=="com" if /I not "%MODE%"=="com" (
  set "PORT=%MODE%"
  set "MODE=com"
)

if /I "%TARGET%"=="az" (
  if /I "%MODE%"=="com" (
    set "ENV=az-delivery-devkit-v4-com3"
  ) else if /I "%MODE%"=="ota" (
    set "ENV=az-delivery-devkit-v4-ota"
  ) else (
    goto :usage
  )
) else if /I "%TARGET%"=="ws" (
  if /I "%MODE%"=="com" (
    set "ENV=waveshare-43c-usb"
  ) else if /I "%MODE%"=="ota" (
    set "ENV=waveshare-43c-ota"
  ) else (
    goto :usage
  )
) else (
  goto :usage
)

set "PIO=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"
if not exist "%PIO%" set "PIO=pio"

if not "%PORT%"=="" (
  echo Uploading prebuilt firmware via %ENV% on %PORT%...
  "%PIO%" run -d "%~dp0." -e "%ENV%" -t nobuild -t upload --upload-port "%PORT%"
) else (
  echo Uploading prebuilt firmware via %ENV%...
  "%PIO%" run -d "%~dp0." -e "%ENV%" -t nobuild -t upload
)

if errorlevel 1 (
  echo [ERROR] PlatformIO upload failed for %ENV%.
  exit /b 1
)
exit /b 0

:usage
echo Usage: upload ^<az^|ws^> ^<com^|ota^> [comX]
echo   e.g. upload az com com6   (or: upload az com6)
echo        upload ws com com6   (or: upload ws com6)
echo        upload az ota
echo        upload ws ota
exit /b 1