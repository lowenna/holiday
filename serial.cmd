@echo off
setlocal

set "ARG1=%~1"
set "ARG2=%~2"
set "ENV=az-delivery-devkit-v4-com3"
set "PORT="

if /I "%ARG1%"=="ws" (
  set "ENV=waveshare-43c-usb"
  set "PORT=%ARG2%"
) else if /I "%ARG1%"=="az" (
  set "ENV=az-delivery-devkit-v4-com3"
  set "PORT=%ARG2%"
) else if not "%ARG1%"=="" (
  set "PORT=%ARG1%"
)

set "PIO=%USERPROFILE%\.platformio\penv\Scripts\pio.exe"
if not exist "%PIO%" set "PIO=pio"

if not "%PORT%"=="" (
  "%PIO%" device monitor -d "%~dp0." -e "%ENV%" -p "%PORT%"
) else (
  "%PIO%" device monitor -d "%~dp0." -e "%ENV%"
)
