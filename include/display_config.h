#pragma once
#include <stdint.h>
#include <stddef.h>

#ifdef BOARD_WAVESHARE_43C
  constexpr int16_t DISP_W       = 800;
  constexpr int16_t DISP_H       = 480;
  constexpr size_t  MAX_BG_BYTES = 262144; // 256 KB on 16MB Flash + 8MB PSRAM
#else
  constexpr int16_t DISP_W       = 320;
  constexpr int16_t DISP_H       = 240;
  constexpr size_t  MAX_BG_BYTES = 65536;  // 64 KB on 4MB Flash
#endif
