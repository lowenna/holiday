@echo off
powershell -NoProfile -Command ^
  "$p = 'src\touch_backlight.cpp'; " ^
  "$c = [IO.File]::ReadAllText($p); " ^
  "if ($c -notmatch '#include <TFT_eSPI.h>') { $c = \"#include <TFT_eSPI.h>`r`n\" + $c }; " ^
  "if ($c -notmatch 'AZTOUCH_TOUCH_CS') { " ^
  "  $defs = \"`r`n#ifndef BOARD_WAVESHARE_43C`r`nconstexpr int8_t AZTOUCH_TOUCH_CS  = 14;`r`nconstexpr int8_t AZTOUCH_TOUCH_IRQ = 27;`r`nconstexpr int8_t AZTOUCH_BL_PIN    = 15;`r`n#endif`r`n\"; " ^
  "  $c = $c -replace '(#include \"touch_backlight.h\")', ('$1' + $defs) " ^
  "}; " ^
  "$c = $c -replace 'extern volatile bool inDimClockMode;', 'extern bool inDimClockMode;'; " ^
  "[IO.File]::WriteAllText($p, $c, (New-Object System.Text.UTF8Encoding $false)); " ^
  "Write-Host 'Patched src\touch_backlight.cpp successfully.'"
