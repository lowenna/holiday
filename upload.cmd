@echo off
setlocal

set "PIO_DIR=%USERPROFILE%\.platformio"
set "PIO=%PIO_DIR%\penv\Scripts\pio.exe"
if not exist "%PIO%" set "PIO=pio"

if "%~1"=="" goto :usage
if "%~2"=="" goto :usage

set "TARGET=%~1"
set "MODE=%~2"
set "OTA_HOST=%~3"
set "BIN="
set "CHIP="

if /I "%TARGET%"=="az" (
  set "BIN=%~dp0firmware\firmware-aztouch.bin"
  set "CHIP=esp32"
  set "BAUD=460800"
) else if /I "%TARGET%"=="aztouch" (
  set "BIN=%~dp0firmware\firmware-aztouch.bin"
  set "CHIP=esp32"
  set "BAUD=460800"
) else if /I "%TARGET%"=="ws" (
  set "BIN=%~dp0firmware\firmware-waveshare-43c.bin"
  set "CHIP=esp32s3"
  set "BAUD=921600"
) else if /I "%TARGET%"=="waveshare" (
  set "BIN=%~dp0firmware\firmware-waveshare-43c.bin"
  set "CHIP=esp32s3"
  set "BAUD=921600"
) else (
  echo [ERROR] Unknown target: %TARGET%
  goto :usage
)

if not exist "%BIN%" (
  echo [ERROR] Firmware binary not found: %BIN%
  echo Run build.cmd first!
  exit /b 1
)

if /I "%MODE%"=="ota" goto :do_ota

set "ESPTOOL=%~dp0tools\esptool.exe"
if exist "%ESPTOOL%" (
  echo Uploading %BIN% to %MODE% via tools\esptool.exe...
  if /I "%CHIP%"=="esp32s3" (
    "%ESPTOOL%" --chip esp32s3 --port %MODE% --baud %BAUD% --before usb-reset --after watchdog-reset write-flash -z --flash-mode dio --flash-freq 80m --flash-size 16MB 0x0 "%~dp0firmware\waveshare-43c-bootloader.bin" 0x8000 "%~dp0firmware\waveshare-43c-partitions.bin" 0xe000 "%~dp0firmware\boot_app0.bin" 0x10000 "%BIN%"
  ) else (
    "%ESPTOOL%" --chip %CHIP% --port %MODE% --baud %BAUD% erase-region 0xe000 0x2000
    "%ESPTOOL%" --chip %CHIP% --port %MODE% --baud %BAUD% write-flash -z 0x10000 "%BIN%"
  )
  if errorlevel 1 (
    echo [ERROR] USB upload failed on %MODE%.
    exit /b 1
  )
  echo [OK] USB upload complete!
  exit /b 0
)

set "PY=%PIO_DIR%\penv\Scripts\python.exe"
if not exist "%PY%" set "PY=python"

"%PY%" -c "import intelhex, serial" >nul 2>&1
if errorlevel 1 (
  echo Installing esptool Python dependencies into PlatformIO penv...
  "%PY%" -m pip install -q intelhex pyserial
)

echo Uploading %BIN% to %MODE% via esptool.py...
if /I "%CHIP%"=="esp32s3" (
  "%PY%" "%PIO_DIR%\packages\tool-esptoolpy\esptool.py" --chip esp32s3 --port %MODE% --baud %BAUD% --before usb_reset --after hard_reset write_flash -z --flash_mode dio --flash_freq 80m --flash_size 16MB 0x0 "%~dp0firmware\waveshare-43c-bootloader.bin" 0x8000 "%~dp0firmware\waveshare-43c-partitions.bin" 0xe000 "%~dp0firmware\boot_app0.bin" 0x10000 "%BIN%"
) else (
  "%PY%" "%PIO_DIR%\packages\tool-esptoolpy\esptool.py" --chip %CHIP% --port %MODE% --baud %BAUD% erase_region 0xe000 0x2000
  "%PY%" "%PIO_DIR%\packages\tool-esptoolpy\esptool.py" --chip %CHIP% --port %MODE% --baud %BAUD% write_flash -z 0x10000 "%BIN%"
)
if errorlevel 1 (
  echo [ERROR] USB upload failed on %MODE%.
  exit /b 1
)
echo [OK] USB upload complete!
exit /b 0

:do_ota
echo Uploading %BIN% via Wi-Fi OTA...
if "%OTA_HOST%"=="" (
  "%PIO_DIR%\penv\Scripts\python.exe" "%~dp0ota_push.py" "%BIN%"
) else (
  "%PIO_DIR%\penv\Scripts\python.exe" "%~dp0ota_push.py" "%BIN%" "%OTA_HOST%"
)
if errorlevel 1 (
  echo [ERROR] OTA upload failed.
  exit /b 1
)
echo [OK] OTA upload complete!
exit /b 0

:usage
echo Usage:
echo   upload.cmd az com3
echo   upload.cmd az ota [ip_or_mdns]
echo   upload.cmd ws com8
echo   upload.cmd ws ota [ip_or_mdns]
exit /b 1
