#pragma once
#ifdef _WIN32
#include "level.h"
#include <windows.h>
typedef struct {
  int material; /* >=0 existing material; -1 import selected source image */
  wchar_t source[32768];
} EdAssetChoice;
bool ew_browse_assets(HWND owner, HINSTANCE instance, HFONT font, const Level *level, const int *materials,
                      const wchar_t *const *names, int count, const uint32_t *atlas, EdAssetChoice *choice);
#endif
