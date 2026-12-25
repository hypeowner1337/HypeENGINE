#pragma once
/* PS1-inspired world colour only. CPU mirror of panel.frag, not a PS1 emulator.
 * Ordered 4x4 pattern in 8-bit colour units; fixed profile, no graphics menu. */
#include <math.h>
static inline float retro_channel(float c, int x, int y) {
  static const int d[4][4] = {{-4,0,-3,1},{2,-2,3,-1},{-3,1,-4,0},{3,-1,2,-2}};
  float v = fminf(255.f, fmaxf(0.f, c * 255.f + (float)d[(unsigned)y & 3][(unsigned)x & 3]));
  return floorf(v / 8.f) / 31.f;
}
static inline void retro_rgb(float c[3], int x, int y) {
  for (int k = 0; k < 3; k++) c[k] = retro_channel(c[k], x, y);
}
