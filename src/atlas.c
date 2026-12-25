// Procedural 1024x1024 atlas: every texture, sign, glyph, icon and effect
// sprite of the game is painted here at start-up. See world.h for the layout
// and for what alpha means.
#include "world.h"

#include "font8.h"

#include <stdlib.h>

uint32_t atlas_px[GAME_ATLAS_SIZE * GAME_ATLAS_SIZE];

// ---------------------------------------------------------------------------
// UTF-8 + font
// ---------------------------------------------------------------------------
int utf8_next(const char **sp)
{
  const unsigned char *s = (const unsigned char *)*sp;
  if (*s == 0)
    return 0;
  if (*s < 0x80) {
    *sp += 1;
    return *s;
  }
  if ((*s & 0xE0) == 0xC0 && (s[1] & 0xC0) == 0x80) {
    *sp += 2;
    return ((*s & 0x1F) << 6) | (s[1] & 0x3F);
  }
  if ((*s & 0xF0) == 0xE0 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    *sp += 3;
    return ((*s & 0x0F) << 12) | ((s[1] & 0x3F) << 6) | (s[2] & 0x3F);
  }
  *sp += 1;
  return '?';
}

int text_len(const char *text)
{
  int n = 0;
  while (utf8_next(&text))
    n++;
  return n;
}

// The generated font stretches every glyph over the whole cell, which ruins
// the small ones: these are drawn by hand, a digit per row's bits.
static const struct {
  uint16_t cp;
  uint8_t rows[GLYPH_H];
} hand_drawn[] = {
  { '.', { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x30, 0x30, 0 } },
  { ',', { 0, 0, 0, 0, 0, 0, 0, 0, 0x30, 0x30, 0x10, 0x20 } },
  { ':', { 0, 0, 0, 0x18, 0x18, 0, 0, 0, 0x18, 0x18, 0, 0 } },
  { ';', { 0, 0, 0, 0x18, 0x18, 0, 0, 0, 0x18, 0x18, 0x08, 0x10 } },
  { '-', { 0, 0, 0, 0, 0, 0x7C, 0x7C, 0, 0, 0, 0, 0 } },
  { 0x2013, { 0, 0, 0, 0, 0, 0x7E, 0x7E, 0, 0, 0, 0, 0 } },
  { 0x2014, { 0, 0, 0, 0, 0, 0xFF, 0xFF, 0, 0, 0, 0, 0 } },
  { '_', { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFE, 0xFE } },
  { '!', { 0x18, 0x3C, 0x3C, 0x3C, 0x3C, 0x18, 0x18, 0x18, 0, 0x18, 0x18, 0 } },
  { '\'', { 0x18, 0x18, 0x18, 0x10, 0, 0, 0, 0, 0, 0, 0, 0 } },
  { '"', { 0x66, 0x66, 0x66, 0x44, 0, 0, 0, 0, 0, 0, 0, 0 } },
  { '|', { 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18, 0x18 } },
  { '+', { 0, 0, 0, 0x18, 0x18, 0x7E, 0x7E, 0x18, 0x18, 0, 0, 0 } },
  { '=', { 0, 0, 0, 0, 0x7E, 0x7E, 0, 0x7E, 0x7E, 0, 0, 0 } },
  { '*', { 0, 0x18, 0x5A, 0x3C, 0x3C, 0x5A, 0x18, 0, 0, 0, 0, 0 } },
  { 0x0419, { 0x24, 0x18, 0x42, 0x66, 0x66, 0x6E, 0x6E, 0x7E, 0x76, 0x76, 0x66, 0x66 } }, // Й
  { 0x0401, { 0x24, 0x24, 0, 0x7E, 0x60, 0x60, 0x60, 0x7C, 0x60, 0x60, 0x60, 0x7E } },    // Ё
};

static int glyph_find(int cp)
{
  for (int i = 0; i < FONT8_COUNT; i++)
    if ((int)font8_codepoints[i] == cp)
      return i;
  return -1;
}

static const uint8_t *glyph_bits(int index)
{
  for (size_t i = 0; i < sizeof hand_drawn / sizeof hand_drawn[0]; i++)
    if (hand_drawn[i].cp == font8_codepoints[index])
      return hand_drawn[i].rows;
  return font8_bits[index];
}

static int glyph_index(int cp)
{
  // Prefer uppercase forms for a stamped-letter look.
  int up = cp;
  if (cp >= 'a' && cp <= 'z')
    up = cp - 'a' + 'A';
  else if (cp >= 0x0430 && cp <= 0x044F) // а..я
    up = cp - 0x20;
  else if (cp == 0x0451) // ё
    up = 0x0401;
  int i = glyph_find(up);
  if (i < 0)
    i = glyph_find(cp);
  if (i < 0)
    i = glyph_find('?');
  return i < 0 ? 0 : i;
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------
#define GLYPH_TOP 768
#define ICON_TOP 800

void atlas_rect(int tex, int *x, int *y, int *w, int *h)
{
  if (tex >= LEVEL_TEXTURE_FIRST && tex < LEVEL_TEXTURE_FIRST + LEVEL_MAX_TEXTURES) {
    int slot = tex - LEVEL_TEXTURE_FIRST;
    *x = 256 + slot % 12 * 64; *y = 832 + slot / 12 * 64; *w = *h = 64;
  } else if (tex >= T_MAGNIT) {
    int i = tex - T_MAGNIT;
    *x = (i % 2) * 512;
    *y = 512 + (i / 2) * 128;
    *w = 512;
    *h = 128;
  } else if (tex == T_LABEL) { // held right in front of the eye: gets more texels
    *x = 0;
    *y = 840;
    *w = 128;
    *h = 160;
  } else {
    *x = (tex % 16) * 64;
    *y = (tex / 16) * 64;
    *w = *h = 64;
  }
}

void atlas_glyph(int cp, int *x, int *y)
{
  int gi = glyph_index(cp);
  *x = (gi % 128) * GLYPH_W;
  *y = GLYPH_TOP + (gi / 128) * GLYPH_H;
}

void atlas_icon(int icon, int *x, int *y)
{
  *x = icon * 32;
  *y = ICON_TOP;
}

// ---------------------------------------------------------------------------
// Brushes. ox, oy: origin of the tile being painted.
// ---------------------------------------------------------------------------
static int ox, oy, ow, oh;

static uint32_t rgba(int r, int g, int b, int a)
{
  r = r < 0 ? 0 : (r > 255 ? 255 : r);
  g = g < 0 ? 0 : (g > 255 ? 255 : g);
  b = b < 0 ? 0 : (b > 255 ? 255 : b);
  a = a < 0 ? 0 : (a > 255 ? 255 : a);
  return ((uint32_t)a << 24) | ((uint32_t)r << 16) | ((uint32_t)g << 8) | (uint32_t)b;
}
static uint32_t rgb(int r, int g, int b) { return rgba(r, g, b, 255); }
static uint32_t lit(int r, int g, int b) { return rgba(r, g, b, 0); } // shines by itself

static void begin(int tex) { atlas_rect(tex, &ox, &oy, &ow, &oh); }

static void px(int x, int y, uint32_t c)
{
  if (x >= 0 && x < ow && y >= 0 && y < oh)
    atlas_px[(oy + y) * GAME_ATLAS_SIZE + ox + x] = c;
}

static uint32_t px_get(int x, int y) { return atlas_px[(oy + y) * GAME_ATLAS_SIZE + ox + x]; }

static uint32_t mul(uint32_t c, float f)
{
  return rgba((int)((float)((c >> 16) & 255) * f), (int)((float)((c >> 8) & 255) * f), (int)((float)(c & 255) * f),
              (int)(c >> 24));
}

static void rect(int x, int y, int w, int h, uint32_t c)
{
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      px(x + i, y + j, c);
}

static void shade_rect(int x, int y, int w, int h, float f)
{
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++)
      if (x + i >= 0 && x + i < ow && y + j >= 0 && y + j < oh)
        px(x + i, y + j, mul(px_get(x + i, y + j), f));
}

static void frame(int x, int y, int w, int h, uint32_t c)
{
  rect(x, y, w, 1, c);
  rect(x, y + h - 1, w, 1, c);
  rect(x, y, 1, h, c);
  rect(x + w - 1, y, 1, h, c);
}

// Light top-left edge, dark bottom-right one: a raised plate.
static void bevel(int x, int y, int w, int h, float up)
{
  shade_rect(x, y, w, 1, 1.0f + up);
  shade_rect(x, y, 1, h, 1.0f + up);
  shade_rect(x, y + h - 1, w, 1, 1.0f - up);
  shade_rect(x + w - 1, y, 1, h, 1.0f - up);
}

static void circle(int cx, int cy, int r, uint32_t c)
{
  for (int y = -r; y <= r; y++)
    for (int x = -r; x <= r; x++)
      if (x * x + y * y <= r * r)
        px(cx + x, cy + y, c);
}

static void line(int x0, int y0, int x1, int y1, uint32_t c)
{
  int n = abs(x1 - x0) > abs(y1 - y0) ? abs(x1 - x0) : abs(y1 - y0);
  for (int i = 0; i <= n; i++)
    px(x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1), c);
}

// Smooth noise 0..1 that wraps around the tile.
static float value_noise(int x, int y, int cell, int seed)
{
  int n = 64 / cell, cx = x / cell, cy = y / cell;
  float fx = (float)(x % cell) / (float)cell, fy = (float)(y % cell) / (float)cell;
  fx = fx * fx * (3.0f - 2.0f * fx);
  fy = fy * fy * (3.0f - 2.0f * fy);
  float a = (float)hash2(cx % n, cy % n, seed), b = (float)hash2((cx + 1) % n, cy % n, seed);
  float c = (float)hash2(cx % n, (cy + 1) % n, seed), d = (float)hash2((cx + 1) % n, (cy + 1) % n, seed);
  return lerpf(lerpf(a, b, fx), lerpf(c, d, fx), fy) / 255.0f;
}

// Mottled base coat: big soft patches, small blocks, a little grain.
static void coat(int r, int g, int b, int seed, float patch, float block, float grain)
{
  for (int y = 0; y < oh; y++) {
    for (int x = 0; x < ow; x++) {
      float f = 1.0f + (value_noise(x & 63, y & 63, 16, seed) - 0.5f) * patch * 2.0f +
                ((float)hash2(x / 2, y / 2, seed + 3) / 255.0f - 0.5f) * block * 2.0f +
                ((float)hash2(x, y, seed + 7) / 255.0f - 0.5f) * grain * 2.0f;
      px(x, y, mul(rgb(r, g, b), f));
    }
  }
}

// Dirt that runs down from y0.
static void streaks(int count, int y0, int max_len, float dark, int seed)
{
  for (int i = 0; i < count; i++) {
    int x = (int)(hash2(i, 1, seed) % 64), len = 6 + (int)hash2(i, 2, seed) % max_len;
    int w = 1 + (int)(hash2(i, 3, seed) % 3);
    for (int y = 0; y < len; y++)
      shade_rect(x, y0 + y, w, 1, lerpf(dark, 1.0f, (float)y / (float)len));
  }
}

static void crack(int x, int y, int len, int seed, uint32_t c)
{
  for (int i = 0; i < len; i++) {
    px(x, y, c);
    int h = (int)hash2(i, 5, seed);
    x += h % 3 - 1;
    y += (h / 3) % 4 ? 1 : 0;
  }
}

static void text_px(int x, int y, const char *s, int scale, uint32_t c)
{
  int cp;
  while ((cp = utf8_next(&s)) != 0) {
    const uint8_t *bits = glyph_bits(glyph_index(cp));
    for (int row = 0; row < GLYPH_H; row++)
      for (int col = 0; col < GLYPH_W; col++)
        if (bits[row] & (0x80 >> col))
          rect(x + col * scale, y + row * scale, scale, scale, c);
    x += GLYPH_W * scale;
  }
}

// ---------------------------------------------------------------------------
// Tiles
// ---------------------------------------------------------------------------
// A 3 m concrete wall panel: seams with tar, drips, worn foot.
static void panel_base(int r, int g, int b, int seed)
{
  coat(r, g, b, seed, 0.09f, 0.05f, 0.035f);
  streaks(9, 2, 34, 0.84f, seed);
  rect(0, 0, 64, 1, rgb(58, 57, 55));
  rect(0, 0, 1, 64, rgb(58, 57, 55));
  shade_rect(0, 1, 64, 1, 1.12f);
  shade_rect(1, 0, 1, 64, 1.10f);
  shade_rect(63, 0, 1, 64, 0.80f);
  shade_rect(0, 63, 64, 1, 0.76f);
  for (int i = 0; i < 64; i++) // smeared tar on the seam
    if (hash2(i, 4, seed) > 176)
      px(i, 1, rgb(62, 60, 58));
}

enum { W_DARK, W_CURTAIN, W_WARM, W_WARM2, W_COLD, W_TV };

static void window(int x, int y, int w, int h, int kind, int seed)
{
  uint32_t white = rgb(176, 173, 162), old = rgb(134, 118, 92);
  uint32_t trim = hash2(seed, 1, 9) % 3 ? white : old;
  shade_rect(x - 2, y - 2, w + 4, h + 5, 0.80f);
  rect(x - 1, y - 1, w + 2, h + 2, trim);
  for (int j = 0; j < h; j++) {
    float v = (float)j / (float)h;
    for (int i = 0; i < w; i++) {
      uint32_t c;
      int grain = (int)hash2(i, j, seed) % 9;
      if (kind == W_WARM || kind == W_WARM2) {
        float f = kind == W_WARM ? 1.0f : 0.80f;
        f *= 1.10f - 0.35f * fabsf((float)i / (float)w - 0.5f) - 0.18f * v;
        c = lit((int)(252 * f) + grain / 2, (int)(198 * f), (int)(112 * f));
      } else if (kind == W_COLD) {
        float f = 1.05f - 0.25f * v;
        c = lit((int)(196 * f), (int)(222 * f) + grain / 2, (int)(200 * f));
      } else if (kind == W_TV) {
        float f = 0.5f + 0.4f * (1.0f - fabsf((float)i / (float)w - 0.6f)) * v;
        c = rgba((int)(80 * f), (int)(130 * f), (int)(215 * f), 90);
      } else {
        float f = 1.25f - 0.7f * v + ((i + j) % 23 < 5 ? 0.25f : 0.0f); // sky slides over the glass
        c = rgb((int)(42 * f), (int)(50 * f) + grain / 3, (int)(60 * f));
      }
      px(x + i, y + j, c);
    }
  }
  if (kind == W_CURTAIN || kind == W_WARM || kind == W_COLD) { // drapes
    int cw = w / 4;
    for (int j = 0; j < h; j++)
      for (int i = 0; i < cw + j / 8; i++) {
        float f = (i / 2) % 2 ? 0.85f : 1.0f;
        uint32_t c = kind == W_CURTAIN ? rgb((int)(120 * f), (int)(116 * f), (int)(108 * f))
                     : kind == W_WARM ? rgba((int)(224 * f), (int)(138 * f), (int)(62 * f), 40)
                                      : rgba((int)(150 * f), (int)(176 * f), (int)(150 * f), 60);
        px(x + i, y + j, c);
        px(x + w - 1 - i, y + j, c);
      }
  }
  if (kind == W_WARM2) { // flower pots, a lamp shade
    for (int i = 0; i < 3; i++) {
      int fx = x + 3 + i * (w / 3);
      rect(fx, y + h - 5, 4, 5, rgb(74, 44, 28));
      rect(fx - 1, y + h - 10, 6, 5, rgb(38, 52, 26));
    }
    rect(x + w / 2 - 4, y, 9, 4, lit(255, 236, 178));
  }
  // Mullions: a wide sash and a narrow one with its little vent pane.
  int mx = x + w * 2 / 3;
  rect(mx, y, 2, h, trim);
  rect(mx, y + h / 4, x + w - mx, 1, trim);
  rect(x - 2, y + h + 1, w + 4, 2, rgb(150, 150, 146)); // tin sill
  shade_rect(x, y + h + 3, w, 2, 0.72f);
  for (int i = 0; i < 4; i++) // rust running off the sill
    shade_rect(x + (int)hash2(i, 7, seed) % w, y + h + 3, 2, 4 + (int)hash2(i, 8, seed) % 10, 0.80f);
}

static void paint_facades(void)
{
  static const uint8_t kinds[6] = { W_DARK, W_CURTAIN, W_WARM, W_WARM2, W_COLD, W_TV };
  for (int i = 0; i < 6; i++) {
    begin(T_WIN_DARK + i);
    panel_base(150, 148, 140, 200 + i);
    window(14, 15, 36, 31, kinds[i], 300 + i);
  }
  begin(T_WIN_BOARD);
  panel_base(144, 142, 134, 207);
  rect(12, 13, 40, 35, rgb(92, 82, 66));
  for (int i = 0; i < 5; i++) {
    int r = 116 + (int)hash2(i, 2, 5) % 30;
    rect(13, 14 + i * 7, 38, 6, rgb(r, r * 84 / 100, r * 60 / 100));
    shade_rect(13, 19 + i * 7, 38, 1, 0.6f);
    px(15, 16 + i * 7, rgb(40, 40, 40));
    px(48, 16 + i * 7, rgb(40, 40, 40));
  }
  rect(26, 24, 9, 12, rgb(18, 20, 24)); // someone broke one plank out
  begin(T_WIN_STAIR); // stairwell: glass blocks between landings
  panel_base(150, 148, 140, 208);
  for (int j = 0; j < 7; j++)
    for (int i = 0; i < 4; i++) {
      int on = hash2(i, j, 31) % 5 != 0;
      uint32_t c = on ? rgba(196, 190, 140, 110) : rgb(38, 44, 48);
      rect(20 + i * 6, 11 + j * 6, 5, 5, c);
      px(20 + i * 6, 11 + j * 6, on ? lit(236, 230, 180) : rgb(70, 76, 80));
    }
  frame(18, 9, 27, 45, rgb(96, 94, 88));
  begin(T_BLANK);
  panel_base(150, 148, 140, 209);
  crack(18, 8, 40, 211, rgb(84, 82, 78));
  begin(T_PLINTH);
  coat(98, 96, 92, 212, 0.10f, 0.06f, 0.05f);
  rect(0, 0, 64, 3, rgb(140, 138, 130));
  shade_rect(0, 3, 64, 2, 0.6f);
  rect(10, 22, 14, 10, rgb(22, 22, 24));
  rect(42, 22, 14, 10, rgb(22, 22, 24));
  for (int i = 0; i < 4; i++) {
    rect(12 + i * 4, 22, 1, 10, rgb(96, 84, 70));
    rect(44 + i * 4, 22, 1, 10, rgb(96, 84, 70));
  }
  for (int y = 40; y < 64; y++) // damp foot
    for (int x = 0; x < 64; x++)
      if ((float)y > 46.0f + value_noise(x, 3, 8, 213) * 14.0f)
        px(x, y, mul(px_get(x, y), 0.66f));
  for (int i = 0; i < 2; i++) { // back wall of a balcony: window and door
    begin(i ? T_BALC_LIT : T_BALC_IN);
    panel_base(140, 138, 130, 214 + i);
    window(8, 16, 22, 28, i ? W_WARM : W_CURTAIN, 330 + i);
    window(38, 12, 16, 46, i ? W_WARM2 : W_DARK, 340 + i);
    rect(38, 42, 16, 16, rgb(150, 146, 134));
    frame(38, 42, 16, 16, rgb(120, 116, 104));
  }
  for (int i = 0; i < 2; i++) { // balcony glazed in by its owner
    begin(i ? T_GLAZED_LIT : T_GLAZED);
    coat(148, 142, 126, 216 + i, 0.05f, 0.04f, 0.03f);
    for (int k = 0; k < 4; k++) {
      int x = 2 + k * 15;
      for (int y = 4; y < 60; y++)
        for (int j = 0; j < 13; j++) {
          float f = 1.2f - 0.6f * (float)y / 60.0f + ((j + y) % 19 < 4 ? 0.2f : 0.0f);
          uint32_t c = i ? lit((int)(236 * f), (int)(184 * f), (int)(100 * f))
                         : rgb((int)(52 * f), (int)(62 * f), (int)(70 * f));
          px(x + j, y, c);
        }
      if (hash2(k, 1, 41 + i) % 2)
        rect(x + 1, 36, 11, 24, i ? rgb(120, 84, 48) : rgb(66, 60, 54)); // junk stacked inside
    }
  }
  begin(T_DOORWAY); // entrance of a house: steel door, intercom, notices
  coat(120, 118, 110, 218, 0.08f, 0.05f, 0.04f);
  rect(14, 6, 36, 58, rgb(52, 50, 48));
  rect(17, 9, 30, 55, rgb(82, 60, 48));
  for (int y = 9; y < 64; y++)
    for (int x = 17; x < 47; x++)
      if (hash2(x / 2, y / 2, 219) > 214)
        px(x, y, rgb(100, 78, 62));
  bevel(17, 9, 30, 55, 0.25f);
  rect(31, 9, 1, 55, rgb(38, 30, 26));
  rect(41, 34, 3, 9, rgb(170, 166, 150));
  rect(52, 30, 7, 12, rgb(150, 152, 156));
  rect(53, 32, 5, 2, lit(90, 220, 110));
  for (int i = 0; i < 4; i++)
    rect(20 + (int)hash2(i, 3, 220) % 18, 18 + i * 8, 8, 6, rgb(206 - i * 12, 202 - i * 9, 180));
  text_px(18, 0, "№4", 1, rgb(210, 206, 190));
  begin(T_CARPET); // the wall carpet, airing on a balcony
  coat(136, 30, 32, 221, 0.04f, 0.08f, 0.05f);
  frame(2, 2, 60, 60, rgb(208, 170, 96));
  frame(4, 4, 56, 56, rgb(40, 22, 30));
  frame(8, 8, 48, 48, rgb(206, 160, 86));
  for (int y = 0; y < 48; y++)
    for (int x = 0; x < 48; x++) {
      int dx = abs(x - 24), dy = abs(y - 24), m = dx + dy;
      if (m < 23 && m % 6 < 2)
        px(8 + x, 8 + y, m % 12 < 6 ? rgb(214, 176, 104) : rgb(38, 54, 92));
      else if (m >= 26 && (dx * dy) % 23 < 4)
        px(8 + x, 8 + y, rgb(196, 140, 76));
    }
}

static void paint_walls(void)
{
  begin(T_CONCRETE_L);
  coat(160, 158, 150, 11, 0.09f, 0.05f, 0.04f);
  streaks(8, 0, 40, 0.88f, 12);
  crack(40, 5, 30, 13, rgb(108, 106, 100));
  begin(T_CONCRETE_D);
  panel_base(108, 107, 102, 23);
  rect(6, 6, 2, 2, rgb(60, 58, 54)); // formwork ties
  rect(56, 6, 2, 2, rgb(60, 58, 54));
  rect(6, 56, 2, 2, rgb(60, 58, 54));
  rect(56, 56, 2, 2, rgb(60, 58, 54));
  begin(T_CONCRETE2);
  coat(136, 134, 126, 59, 0.10f, 0.06f, 0.04f);
  for (int y = 7; y < 64; y += 8) // board marks
    shade_rect(0, y, 64, 1, 0.88f);
  streaks(10, 0, 50, 0.86f, 60);
  begin(T_WALLINT); // whitewash above, oil paint below, a stripe between
  coat(168, 168, 156, 67, 0.08f, 0.04f, 0.03f);
  rect(0, 30, 64, 34, rgb(82, 112, 96));
  for (int y = 30; y < 64; y++)
    for (int x = 0; x < 64; x++)
      px(x, y, mul(px_get(x, y), 0.92f + 0.16f * value_noise(x, y, 8, 68)));
  rect(0, 29, 64, 2, rgb(58, 70, 62));
  for (int i = 0; i < 12; i++) { // chipped paint shows the plaster
    int x = (int)hash2(i, 1, 69) % 60, y = 32 + (int)hash2(i, 2, 69) % 28;
    rect(x, y, 2 + (int)hash2(i, 3, 69) % 5, 1 + (int)hash2(i, 4, 69) % 4, rgb(156, 154, 142));
  }
  streaks(6, 0, 28, 0.86f, 70);
  begin(T_BRICK);
  coat(150, 146, 136, 71, 0.05f, 0.04f, 0.04f);
  for (int r = 0; r < 8; r++)
    for (int c = -1; c < 4; c++) {
      int x = c * 16 + (r % 2) * 8, k = (int)hash2(c + (r % 2) * 7, r, 72) % 40;
      for (int j = 0; j < 7; j++)
        for (int i = 0; i < 15; i++)
          px(x + i, r * 8 + j, mul(rgb(150 + k / 2, 90 + k / 3, 68 + k / 4),
                                   (j == 0 ? 1.12f : 1.0f) * (0.94f + (float)(hash2(x + i, r * 8 + j, 73) % 14) * 0.01f)));
    }
  begin(T_PLASTER);
  coat(172, 158, 118, 74, 0.10f, 0.05f, 0.03f);
  streaks(8, 0, 40, 0.84f, 75);
  for (int y = 40; y < 64; y++)
    for (int x = 0; x < 64; x++)
      if (value_noise(x, y, 8, 76) > 0.62f)
        px(x, y, rgb(136, 88, 70)); // plaster fell off the brick
  begin(T_PARAPET);
  coat(152, 150, 142, 53, 0.08f, 0.05f, 0.04f);
  rect(0, 0, 64, 6, rgb(120, 122, 124)); // tin cap
  shade_rect(0, 6, 64, 2, 0.6f);
  streaks(14, 6, 40, 0.80f, 54);
  begin(T_MOSAIC); // small ceramic tiles, some lost
  coat(128, 126, 120, 77, 0.05f, 0.03f, 0.03f);
  for (int y = 0; y < 16; y++)
    for (int x = 0; x < 16; x++) {
      int k = (int)hash2(x, y, 78);
      if (k % 23 == 0)
        continue;
      bool blue = (x + y) % 8 == 0 || (x - y + 16) % 8 == 0;
      rect(x * 4, y * 4, 3, 3, blue ? rgb(72, 104 + k % 16, 138) : rgb(176 + k % 18, 172 + k % 18, 158));
    }
  begin(T_FENCE); // concrete fence PO-2: rows of raised diamonds
  coat(140, 138, 130, 79, 0.07f, 0.05f, 0.04f);
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++)
      for (int j = -7; j <= 7; j++)
        for (int i = -7; i <= 7; i++)
          if (abs(i) + abs(j) <= 7) {
            float f = abs(i) + abs(j) == 7 ? 0.72f : (i + j < 0 ? 1.18f : 0.88f);
            int x = c * 16 + 8 + i, y = r * 16 + 8 + j;
            px(x, y, mul(px_get(x, y), f));
          }
  streaks(8, 0, 40, 0.86f, 80);
  begin(T_GRIME);
  coat(112, 108, 98, 127, 0.16f, 0.09f, 0.06f);
  streaks(16, 0, 56, 0.62f, 128);
  for (int k = 0; k < 2; k++) {
    begin(k ? T_SHEETBLUE : T_SHEET); // profiled steel sheet
    coat(k ? 74 : 138, k ? 98 : 140, k ? 128 : 142, 81 + k, 0.05f, 0.03f, 0.02f);
    for (int x = 0; x < 64; x++) {
      static const float ridge[8] = { 1.16f, 1.10f, 1.0f, 0.96f, 0.72f, 0.80f, 0.92f, 1.02f };
      shade_rect(x, 0, 1, 64, ridge[x % 8]);
    }
    streaks(7, 0, 50, 0.80f, 83 + k);
    for (int x = 2; x < 64; x += 16)
      rect(x, 3, 2, 2, rgb(70, 60, 54));
  }
  begin(T_SHUTTER);
  coat(150, 152, 150, 85, 0.05f, 0.03f, 0.02f);
  for (int y = 0; y < 64; y += 5) {
    shade_rect(0, y, 64, 1, 0.62f);
    shade_rect(0, y + 1, 64, 1, 1.12f);
  }
  text_px(6, 26, "НЕ ПАРК", 1, rgb(170, 40, 36));
  begin(T_BLACK);
  rect(0, 0, 64, 64, rgb(10, 10, 12));
  begin(T_WHITE);
  rect(0, 0, 64, 64, rgb(255, 255, 255));
  begin(T_RUBBLE);
  coat(96, 94, 90, 113, 0.12f, 0.12f, 0.08f);
  for (int i = 0; i < 40; i++) {
    int x = (int)hash2(i, 7, 3) % 58, y = (int)hash2(i, 8, 3) % 58, w = 3 + (int)hash2(i, 9, 3) % 5, g = 116 + (int)hash2(i, 6, 3) % 40;
    rect(x, y, w, 3, rgb(g, g - 3, g - 10));
    shade_rect(x, y + 3, w, 1, 0.55f);
  }
}

static void paint_floors(void)
{
  begin(T_TILEFLOOR); // metro-like granite squares with a worn lane
  coat(142, 140, 132, 89, 0.08f, 0.04f, 0.03f);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int k = (int)hash2(x / 16, y / 16, 90) % 5;
      float f = k == 0 ? 0.80f : (k == 1 ? 1.08f : 1.0f);
      if (x % 16 == 0 || y % 16 == 0)
        f = 0.62f;
      px(x, y, mul(px_get(x, y), f));
    }
  crack(20, 18, 26, 91, rgb(84, 82, 78));
  begin(T_ASPHALT);
  coat(84, 84, 84, 92, 0.12f, 0.08f, 0.10f);
  crack(10, 6, 44, 93, rgb(48, 48, 48));
  crack(44, 20, 30, 94, rgb(48, 48, 48));
  rect(30, 40, 20, 14, rgb(66, 66, 68)); // patch
  begin(T_PAVING);
  coat(126, 122, 114, 95, 0.08f, 0.05f, 0.04f);
  for (int r = 0; r < 8; r++)
    for (int c = 0; c < 5; c++) {
      int x = c * 16 - (r % 2) * 8, k = (int)hash2(c + r % 2, r, 96) % 5;
      if (k < 2)
        shade_rect(x, r * 8, 16, 8, k ? 0.88f : 1.08f);
      shade_rect(x, r * 8, 1, 8, 0.6f);
      shade_rect(x, r * 8, 16, 1, 0.6f);
    }
  begin(T_ROOF); // bitumen felt
  coat(88, 88, 88, 83, 0.12f, 0.05f, 0.09f);
  for (int x = 0; x < 64; x += 21) {
    shade_rect(x, 0, 2, 64, 0.62f);
    shade_rect(x + 2, 0, 1, 64, 1.18f);
  }
  rect(8, 30, 14, 10, rgb(66, 66, 68));
  begin(T_GROUND);
  coat(94, 88, 72, 79, 0.18f, 0.10f, 0.08f);
  for (int i = 0; i < 70; i++) {
    int k = (int)hash2(i, 3, 5) % 3;
    rect((int)hash2(i, 1, 5) % 62, (int)hash2(i, 2, 5) % 62, 2, 1 + k / 2,
         k ? rgb(66, 74, 44) : rgb(132, 126, 112)); // stunted grass, gravel
  }
  begin(T_GRATE);
  rect(0, 0, 64, 64, rgb(34, 34, 36));
  for (int i = 0; i < 64; i += 6) {
    rect(i, 0, 2, 64, rgb(122, 118, 112));
    rect(0, i, 64, 1, rgb(96, 88, 80));
  }
  for (int i = 0; i < 24; i++)
    shade_rect((int)hash2(i, 1, 84) % 60, (int)hash2(i, 2, 84) % 60, 6, 6, 0.8f);
  begin(T_STAIRS); // tread: worn middle, painted nosing at both short edges
  coat(146, 144, 136, 101, 0.07f, 0.04f, 0.04f);
  shade_rect(16, 0, 32, 64, 1.08f);
  rect(0, 0, 64, 5, rgb(176, 148, 58));
  rect(0, 59, 64, 5, rgb(176, 148, 58));
  for (int i = 0; i < 40; i++)
    rect(14 + (int)hash2(i, 1, 102) % 34, (int)hash2(i, 2, 102) % 5 + (i % 2 ? 59 : 0), 3, 2, rgb(150, 146, 134));
  begin(T_STAIRSIDE);
  coat(112, 110, 104, 103, 0.07f, 0.04f, 0.04f);
  streaks(10, 0, 40, 0.86f, 104);
  begin(T_WOOD);
  for (int r = 0; r < 4; r++)
    for (int y = 0; y < 16; y++)
      for (int x = 0; x < 64; x++) {
        float f = 0.84f + 0.24f * value_noise(x, (y * 4 + r * 16) & 63, 4, 105 + r) +
                  (float)(hash2(r, 1, 106) % 20) * 0.01f;
        if (y == 0)
          f = 0.46f;
        px(x, r * 16 + y, mul(rgb(140, 112, 76), f));
      }
  for (int r = 0; r < 4; r++) {
    rect(4, r * 16 + 7, 2, 2, rgb(62, 58, 54));
    rect(58, r * 16 + 7, 2, 2, rgb(62, 58, 54));
  }
  begin(T_CARDBOARD);
  coat(172, 138, 92, 107, 0.05f, 0.03f, 0.03f);
  rect(28, 0, 8, 64, rgb(196, 168, 122));
  rect(0, 31, 64, 1, rgb(120, 92, 58));
  text_px(6, 42, "ВЕРХ", 1, rgb(96, 70, 44));
  frame(0, 0, 64, 64, rgb(118, 92, 60));
  begin(T_BEER); // stacked beer crates
  for (int r = 0; r < 4; r++) {
    rect(0, r * 16, 64, 16, r % 2 ? rgb(152, 40, 34) : rgb(38, 86, 60));
    for (int i = 0; i < 8; i++) {
      rect(2 + i * 8, r * 16 + 3, 5, 9, rgb(20, 18, 16));
      rect(3 + i * 8, r * 16 + 4, 3, 8, rgb(92, 60, 24));
      px(4 + i * 8, r * 16 + 5, rgb(190, 160, 90));
    }
    shade_rect(0, r * 16, 64, 1, 1.4f);
    shade_rect(0, r * 16 + 15, 64, 1, 0.5f);
  }
  begin(T_PIPEWRAP); // foil over insulation, wire every half metre
  coat(158, 160, 160, 108, 0.10f, 0.12f, 0.04f);
  for (int x = 0; x < 64; x += 10)
    shade_rect(x, 0, 1, 64, 0.5f);
  for (int i = 0; i < 6; i++)
    rect((int)hash2(i, 1, 109) % 56, (int)hash2(i, 2, 109) % 58, 7, 5, rgb(120, 96, 56)); // glass wool sticks out
  for (int k = 0; k < 3; k++) {
    static const uint8_t col[3][3] = { { 78, 104, 136 }, { 88, 118, 88 }, { 148, 96, 66 } };
    begin(T_BALC_BLUE + k); // balcony fronts
    coat(col[k][0], col[k][1], col[k][2], 110 + k, 0.08f, 0.04f, 0.03f);
    for (int x = 0; x < 64; x += 8) {
      shade_rect(x, 0, 2, 64, 0.72f);
      shade_rect(x + 3, 0, 2, 64, 1.12f);
    }
    rect(0, 0, 64, 3, rgb(120, 112, 100));
    streaks(8, 3, 50, 0.72f, 114 + k);
  }
  begin(T_LAUNDRY);
  for (int i = 0; i < 4; i++) {
    static const uint8_t c[4][3] = { { 206, 202, 192 }, { 120, 60, 60 }, { 92, 110, 140 }, { 190, 180, 130 } };
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 16; x++)
        px(i * 16 + x, y, mul(rgb(c[i][0], c[i][1], c[i][2]), 0.86f + 0.14f * sinf((float)x * 1.1f) + (i % 2 && y % 10 < 3 ? 0.2f : 0.0f)));
  }
}

static void paint_metal(void)
{
  begin(T_RUST);
  coat(120, 80, 60, 71, 0.18f, 0.12f, 0.06f);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      if (value_noise(x, y, 8, 72) > 0.66f)
        px(x, y, mul(rgb(132, 126, 116), 0.9f + 0.2f * value_noise(x, y, 4, 74)));
  begin(T_RUSTDARK);
  coat(82, 62, 52, 73, 0.18f, 0.10f, 0.06f);
  begin(T_METAL);
  coat(128, 130, 132, 121, 0.08f, 0.04f, 0.03f);
  streaks(8, 0, 40, 0.84f, 122);
  bevel(0, 0, 64, 64, 0.2f);
  static const uint8_t paint[4][3] = { { 182, 34, 30 }, { 52, 84, 130 }, { 206, 164, 44 }, { 62, 108, 74 } };
  for (int k = 0; k < 4; k++) {
    begin(T_RED + k); // enamel with chips and rust at the edges
    coat(paint[k][0], paint[k][1], paint[k][2], 123 + k, 0.07f, 0.03f, 0.03f);
    for (int i = 0; i < 9; i++) {
      int x = (int)hash2(i, 1, 130 + k) % 60, y = (int)hash2(i, 2, 130 + k) % 60;
      rect(x, y, 2 + (int)hash2(i, 3, 130 + k) % 3, 1 + (int)hash2(i, 4, 130 + k) % 2, rgb(104, 76, 62));
    }
  }
  for (int k = 0; k < 2; k++) {
    begin(k ? T_REDWHITE : T_HAZARD);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        bool a = k ? (x / 16) % 2 == 0 : ((x + y) / 16) % 2 == 0;
        uint32_t c = k ? (a ? rgb(190, 40, 36) : rgb(214, 210, 200)) : (a ? rgb(210, 166, 38) : rgb(34, 33, 32));
        px(x, y, mul(c, 0.86f + 0.2f * value_noise(x, y, 8, 131 + k)));
      }
  }
  begin(T_CAR);
  coat(150, 158, 150, 133, 0.04f, 0.02f, 0.015f);
  shade_rect(0, 46, 64, 18, 0.72f); // road salt
  rect(0, 40, 64, 2, rgb(60, 60, 60));
  rect(31, 0, 1, 46, rgb(70, 72, 70));
  rect(36, 32, 6, 2, rgb(40, 40, 40));
  begin(T_CARGLASS);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      px(x, y, mul(rgb(46, 56, 64), 1.3f - 0.6f * (float)y / 64.0f + ((x + y) % 40 < 8 ? 0.3f : 0.0f)));
  frame(0, 0, 64, 64, rgb(24, 24, 24));
  begin(T_TYRE);
  coat(34, 34, 36, 134, 0.05f, 0.05f, 0.04f);
  circle(32, 32, 17, rgb(120, 122, 124));
  circle(32, 32, 13, rgb(84, 86, 88));
  circle(32, 32, 4, rgb(40, 40, 42));
  begin(T_LAMP);
  rect(0, 0, 64, 64, lit(255, 236, 190));
  begin(T_STEEL); // tool steel, scratched lengthwise
  coat(150, 152, 156, 135, 0.05f, 0.02f, 0.03f);
  for (int i = 0; i < 26; i++)
    shade_rect((int)hash2(i, 1, 136) % 40, (int)hash2(i, 2, 136) % 64, 24, 1, hash2(i, 3, 136) % 2 ? 1.18f : 0.84f);
  begin(T_CHIPPED); // tool paint, dark with grease, knocked off to steel here and there
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float n = value_noise(x, y, 8, 137) * 0.55f + value_noise(x, y, 4, 138) * 0.45f;
      uint32_t c = n > 0.77f ? rgb(112, 108, 104) : (n > 0.70f ? rgb(74, 34, 26) : rgb(142, 34, 28));
      px(x, y, mul(c, 0.72f + 0.42f * value_noise(x, y, 16, 139)));
    }
  begin(T_RUBBER);
  coat(40, 40, 43, 140, 0.05f, 0.04f, 0.03f);
  for (int x = 0; x < 64; x += 4)
    shade_rect(x, 0, 2, 64, 0.70f);
  begin(T_BRASS);
  coat(178, 142, 72, 141, 0.06f, 0.04f, 0.03f);
  bevel(0, 0, 64, 64, 0.2f);
}

static void paint_props(void)
{
  for (int k = 0; k < 2; k++) {
    begin(k ? T_SHOPGLASS2 : T_SHOPGLASS); // lit shop window: shelves behind the glass
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        float f = 1.04f - 0.30f * (float)y / 64.0f;
        px(x, y, rgba((int)(236 * f), (int)(232 * f), (int)((k ? 206 : 220) * f), 0));
      }
    for (int r = 0; r < 3; r++) {
      int y = 20 + r * 14;
      for (int i = 0; i < 12; i++) {
        int h = 6 + (int)hash2(i, r, 150 + k) % 5, c = (int)hash2(i, r, 152 + k) % 6;
        static const uint8_t pal[2][6][3] = {
          { { 200, 60, 50 }, { 230, 190, 60 }, { 70, 130, 80 }, { 220, 220, 214 }, { 90, 110, 170 }, { 190, 120, 60 } },
          { { 92, 52, 26 }, { 40, 84, 50 }, { 150, 34, 40 }, { 210, 184, 110 }, { 70, 40, 24 }, { 200, 200, 196 } },
        };
        rect(3 + i * 5, y + 11 - h, 4, h, rgba(pal[k][c][0], pal[k][c][1], pal[k][c][2], 60));
        if (k)
          rect(4 + i * 5, y + 11 - h - 2, 2, 2, rgba(pal[k][c][0], pal[k][c][1], pal[k][c][2], 60)); // bottle necks
      }
      rect(0, y + 11, 64, 2, rgba(120, 116, 106, 80));
    }
    rect(0, 0, 64, 2, rgb(52, 54, 58));
    rect(0, 60, 64, 4, rgb(52, 54, 58));
    rect(0, 0, 2, 64, rgb(52, 54, 58));
    rect(62, 0, 2, 64, rgb(52, 54, 58));
    rect(5, 6, 22, 11, k ? lit(190, 24, 36) : lit(214, 40, 38)); // price leaflet
    text_px(8, 6, k ? "18" : "99", 1, lit(255, 250, 240));
  }
  begin(T_SHOPDOOR);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      px(x, y, rgba(214 - y, 212 - y, 194 - y, 20));
  frame(0, 0, 64, 64, rgb(54, 56, 60));
  rect(30, 0, 4, 64, rgb(54, 56, 60));
  rect(26, 28, 2, 14, rgb(190, 190, 186));
  rect(36, 28, 2, 14, rgb(190, 190, 186));
  rect(8, 14, 16, 8, lit(60, 150, 80));
  rect(40, 14, 16, 8, lit(190, 30, 36));
  rect(0, 56, 64, 8, rgb(96, 96, 98));
  static const char *poster[3][4] = {
    { "КУПЛЮ", "ВОЛОСЫ", "ДОРОГО", "24-15" },
    { "ПИВО", "49.90", "АКЦИЯ", "18+" },
    { "СДАМ", "КОМНАТУ", "БЕЗ", "ОКОН" },
  };
  for (int k = 0; k < 3; k++) {
    begin(T_POSTER1 + k);
    static const uint8_t bg[3][3] = { { 214, 196, 72 }, { 196, 38, 40 }, { 206, 208, 204 } };
    coat(bg[k][0], bg[k][1], bg[k][2], 155 + k, 0.05f, 0.03f, 0.03f);
    uint32_t ink = k == 1 ? rgb(250, 238, 200) : rgb(30, 30, 40);
    for (int i = 0; i < 4; i++)
      text_px((64 - text_len(poster[k][i]) * 8) / 2, 4 + i * 14, poster[k][i], 1, ink);
    shade_rect(0, 31, 64, 1, 0.8f);
    rect(52, 56, 12, 8, rgb(120, 116, 106));
  }
  begin(T_CLOCK);
  rect(0, 0, 64, 64, rgb(40, 42, 46));
  circle(32, 32, 29, lit(238, 236, 220));
  for (int i = 0; i < 12; i++)
    circle(32 + (int)(24.0f * sinf((float)i * 0.5236f)), 32 - (int)(24.0f * cosf((float)i * 0.5236f)), 1, rgb(30, 30, 34));
  for (int k = 0; k < 2; k++) {
    line(32 + k, 32, 32 + k, 14, rgb(24, 24, 28));
    line(32, 32 + k, 44, 38 + k, rgb(24, 24, 28));
  }
  begin(T_BOARDBLUE);
  coat(28, 74, 138, 160, 0.03f, 0.02f, 0.02f);
  frame(1, 1, 62, 62, rgb(220, 222, 224));
  begin(T_SCREEN);
  rect(0, 0, 64, 64, rgb(20, 24, 22));
  text_px(4, 8, "ПОЕЗД", 1, lit(250, 150, 40));
  text_px(4, 24, "00:47", 1, lit(250, 150, 40));
  text_px(4, 42, "101 КМ", 1, lit(250, 150, 40));
  // Train: a green suburban set with a cream band.
  begin(T_TRAINWIN);
  coat(54, 96, 78, 161, 0.05f, 0.03f, 0.02f);
  rect(0, 8, 64, 30, rgb(196, 188, 158));
  for (int i = 0; i < 2; i++) {
    rect(4 + i * 32, 10, 24, 25, rgb(40, 42, 44));
    for (int y = 0; y < 22; y++)
      for (int x = 0; x < 22; x++)
        px(5 + i * 32 + x, 12 + y, lit(250 - y * 3, 214 - y * 3, 138 - y * 2));
    rect(5 + i * 32, 18, 22, 1, rgb(60, 60, 60));
    rect(9 + i * 32, 26, 5, 8, rgb(66, 44, 34)); // seat backs
    rect(18 + i * 32, 26, 5, 8, rgb(66, 44, 34));
  }
  rect(0, 40, 64, 3, rgb(190, 54, 44));
  streaks(8, 43, 14, 0.78f, 162);
  begin(T_TRAINDOOR);
  coat(150, 60, 44, 163, 0.05f, 0.03f, 0.02f);
  for (int i = 0; i < 2; i++) {
    frame(1 + i * 31, 1, 31, 62, rgb(40, 36, 34));
    rect(8 + i * 32, 8, 16, 22, lit(250, 220, 150));
    frame(7 + i * 32, 7, 18, 24, rgb(40, 40, 40));
  }
  begin(T_TRAINLOW);
  coat(40, 40, 42, 164, 0.08f, 0.06f, 0.05f);
  for (int i = 0; i < 4; i++)
    rect(4 + i * 16, 10, 10, 26, rgb(62, 58, 54));
  begin(T_TRAINFRONT);
  coat(54, 96, 78, 165, 0.05f, 0.03f, 0.02f);
  rect(0, 34, 64, 14, rgb(190, 54, 44));
  rect(6, 8, 23, 20, rgb(30, 36, 42));
  rect(35, 8, 23, 20, rgb(30, 36, 42));
  shade_rect(8, 9, 8, 16, 1.6f);
  shade_rect(38, 9, 8, 16, 1.6f);
  rect(22, 0, 20, 6, lit(250, 160, 50));
  circle(12, 41, 5, lit(255, 244, 214));
  circle(52, 41, 5, lit(255, 244, 214));
  begin(T_LABEL); // extinguisher label, 128x160: ОП-5, how to use it, what it puts out
  coat(228, 222, 204, 170, 0.04f, 0.02f, 0.02f);
  rect(0, 0, 128, 34, rgb(150, 20, 22));
  rect(0, 34, 128, 2, rgb(228, 176, 60));
  text_px(33, 5, "ОП-5", 2, rgb(70, 8, 8));
  text_px(32, 4, "ОП-5", 2, rgb(255, 244, 214));
  text_px(16, 39, "ОГНЕТУШИТЕЛЬ", 1, rgb(150, 20, 22));
  for (int i = 0; i < 3; i++) { // pull the pin, aim the horn, squeeze
    int x = 4 + i * 41;
    rect(x, 54, 38, 42, rgb(246, 243, 230));
    frame(x, 54, 38, 42, rgb(38, 38, 42));
    text_px(x + 3, 56, i == 0 ? "1" : (i == 1 ? "2" : "3"), 1, rgb(150, 20, 22));
    uint32_t red = rgb(186, 30, 28), ink = rgb(38, 38, 42);
    if (i == 0) {
      rect(x + 16, 72, 10, 20, red);
      rect(x + 18, 68, 6, 4, ink);
      circle(x + 30, 66, 4, ink);
      circle(x + 30, 66, 2, rgb(246, 243, 230));
      line(x + 24, 68, x + 27, 67, ink);
    } else if (i == 1) {
      rect(x + 6, 74, 8, 18, red);
      line(x + 11, 72, x + 20, 66, ink);
      line(x + 11, 73, x + 20, 67, ink);
      for (int k = 0; k < 5; k++)
        line(x + 21, 67, x + 34, 62 + k * 5, rgb(120, 150, 170));
    } else {
      rect(x + 7, 74, 8, 18, red);
      rect(x + 5, 68, 14, 2, ink);
      rect(x + 5, 72, 14, 2, ink);
      for (int k = 0; k < 9; k++) // the fire
        line(x + 22 + k, 92, x + 26, 92 - (k < 5 ? 6 + k * 4 : 38 - k * 4), k % 2 ? rgb(228, 120, 30) : rgb(214, 60, 24));
    }
  }
  static const char *const classes[4] = { "A", "B", "C", "E" };
  for (int i = 0; i < 4; i++) {
    int x = 5 + i * 31;
    rect(x, 101, 25, 20, i == 3 ? rgb(40, 82, 146) : rgb(186, 30, 28));
    text_px(x + 9, 105, classes[i], 1, rgb(250, 246, 230));
  }
  for (int i = 0; i < 4; i++)
    rect(5, 126 + i * 5, 118 - (int)hash2(i, 9, 170) % 46, 2, rgb(104, 102, 98));
  text_px(5, 147, "ГОДЕН ДО 1997", 1, rgb(38, 38, 42));
  for (int i = 0; i < 26; i++) // worn at the edges
    rect((int)(i % 2 ? hash2(i, 1, 176) % 5 : 122 + hash2(i, 1, 176) % 5), (int)hash2(i, 2, 176) % 158, 3, 2, rgb(178, 40, 34));
  begin(T_GAUGE); // the needle is a separate part
  rect(0, 0, 64, 64, rgb(40, 40, 42));
  circle(32, 32, 28, rgb(226, 222, 206));
  for (int a = -60; a <= 60; a++) {
    float t = (float)a * 0.0349f; // -120..120 degrees
    for (int r = 19; r < 25; r++)
      px(32 + (int)((float)r * sinf(t)), 32 - (int)((float)r * cosf(t)),
         a < -28 ? rgb(196, 44, 36) : (a > 40 ? rgb(196, 44, 36) : rgb(56, 146, 70)));
  }
  circle(32, 32, 4, rgb(30, 30, 32));
  begin(T_GLOVE); // cotton work glove: fine ribs, grey with use
  coat(206, 204, 194, 171, 0.05f, 0.02f, 0.02f);
  for (int x = 0; x < 64; x += 2)
    shade_rect(x, 0, 1, 64, 0.91f);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float dirt = value_noise(x, y, 16, 172);
      if (dirt > 0.55f)
        px(x, y, mul(px_get(x, y), 1.0f - (dirt - 0.55f) * 0.9f));
    }
  begin(T_SLEEVE); // padded jacket: soft folds across the arm, no hard stripes
  coat(74, 78, 60, 173, 0.07f, 0.03f, 0.04f);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float f = sinf((float)x * 0.39f + 1.6f * value_noise(x, y, 16, 178));
      px(x, y, mul(px_get(x, y), 0.92f + 0.13f * f));
    }
  begin(T_PADDLE); // red handle grip
  coat(186, 32, 34, 174, 0.05f, 0.03f, 0.02f);
  for (int x = 0; x < 64; x += 8)
    shade_rect(x, 0, 2, 64, 0.80f);
  begin(T_MAILBOX);
  coat(52, 84, 130, 175, 0.05f, 0.03f, 0.03f);
  for (int r = 0; r < 4; r++)
    for (int c = 0; c < 4; c++) {
      frame(c * 16, r * 16, 16, 16, rgb(30, 46, 72));
      rect(4 + c * 16, 4 + r * 16, 8, 1, rgb(20, 24, 30));
    }
  begin(T_TOILET);
  coat(210, 212, 206, 176, 0.03f, 0.02f, 0.02f);
  begin(T_FIREBOARD); // the red board every Soviet yard had
  coat(176, 32, 28, 177, 0.06f, 0.03f, 0.03f);
  frame(1, 1, 62, 62, rgb(226, 222, 206));
  text_px(3, 4, "ПОЖАР", 1, rgb(236, 232, 216));
  text_px(44, 4, " 01", 1, rgb(236, 232, 216));
  rect(8, 22, 3, 36, rgb(130, 96, 58));
  rect(6, 48, 7, 11, rgb(60, 62, 66));
  rect(50, 22, 3, 34, rgb(130, 96, 58));
  rect(46, 22, 8, 7, rgb(70, 72, 76));
}

// Decals and sprites: here alpha is opacity.
static void paint_sprites(void)
{
  begin(T_ARROW); // stencilled road arrow, points up the tile
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int dx = abs(x - 32);
      bool on = (y >= 4 && y < 30 && dx <= y - 4) || (y >= 30 && y < 62 && dx < 8);
      if (y < 30 && dx > 25)
        on = false;
      px(x, y, on && value_noise(x, y, 4, 180) > 0.22f ? rgba(255, 255, 255, 235) : 0x00FFFFFF);
    }
  begin(T_CRACK);
  rect(0, 0, 64, 64, 0x00202020);
  for (int i = 0; i < 5; i++) {
    float a = (float)i * 1.2566f + 0.4f, x = 32, y = 32;
    for (int s = 0; s < 30; s++) {
      a += ((float)(hash2(s, i, 181) % 100) - 50.0f) * 0.012f;
      x += cosf(a);
      y += sinf(a);
      px((int)x, (int)y, rgba(28, 27, 26, 220 - s * 5));
      px((int)x + 1, (int)y, rgba(28, 27, 26, 130 - s * 4));
    }
  }
  for (int k = 0; k < 2; k++) {
    begin(k ? T_STAIN : T_PUDDLE);
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        float d = sqrtf((float)((x - 32) * (x - 32) + (y - 32) * (y - 32))) / 32.0f;
        float edge = d + (value_noise(x, y, 8, 182 + k) - 0.5f) * 0.55f;
        int a = edge < 0.72f ? (k ? (int)(150.0f * (0.9f - edge)) : 150) : 0;
        float sheen = 1.0f + 0.35f * value_noise(x, (y * 3) & 63, 16, 184);
        px(x, y, k ? rgba(36, 32, 28, a) : rgba((int)(104 * sheen), (int)(112 * sheen), (int)(118 * sheen), a));
      }
  }
  begin(T_DASH);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      px(x, y, rgba(255, 255, 255, value_noise(x, y, 4, 185) > 0.24f ? 230 : 0));
  begin(T_MESH); // chain link
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      int a = (x + y) % 8, b = (x - y + 64) % 8;
      px(x, y, a == 0 || b == 0 ? rgba(128, 128, 124, 255) : 0x00808080);
    }
  begin(T_BRANCH); // bare crown
  rect(0, 0, 64, 64, 0x00302C28);
  for (int i = 0; i < 34; i++) {
    float x = 32.0f, y = 63.0f, a = -1.5708f + ((float)(hash2(i, 1, 186) % 100) - 50.0f) * 0.012f;
    int len = 26 + (int)hash2(i, 2, 186) % 40;
    for (int s = 0; s < len; s++) {
      a += ((float)(hash2(s, i, 187) % 100) - 50.0f) * 0.010f + (x > 32.0f ? 0.010f : -0.010f);
      x += cosf(a);
      y += sinf(a);
      px((int)x, (int)y, rgba(50, 46, 42, 255));
      if (s < 18)
        px((int)x + 1, (int)y, rgba(62, 57, 51, 255));
    }
  }
  begin(T_GRASS);
  rect(0, 0, 64, 64, 0x00605C3C);
  for (int i = 0; i < 46; i++) {
    int x = (int)hash2(i, 1, 188) % 62, h = 14 + (int)hash2(i, 2, 188) % 44, lean = (int)hash2(i, 3, 188) % 13 - 6;
    int g = (int)hash2(i, 4, 188) % 34;
    for (int y = 0; y < h; y++)
      px(x + lean * y / h, 63 - y, rgba(98 + g, 96 + g, 56 + g / 2, 255));
  }
  for (int k = 0; k < 2; k++) {
    begin(T_PUFF + k); // billow: lumpy disc, lit from above
    for (int y = 0; y < 64; y++)
      for (int x = 0; x < 64; x++) {
        float dx = (float)(x - 32) / 32.0f, dy = (float)(y - 32) / 32.0f, d = sqrtf(dx * dx + dy * dy);
        float n = value_noise(x, y, 16, 190 + k) * 0.6f + value_noise(x, y, 8, 192 + k) * 0.4f;
        float a = clampf((1.0f - d) * 1.9f - (1.0f - n) * 0.95f, 0.0f, 1.0f);
        int c = (int)(214.0f + 40.0f * n - 26.0f * dy);
        px(x, y, rgba(c, c, c, (int)(a * 255.0f)));
      }
  }
  begin(T_GLOW);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float dx = ((float)x - 31.5f) / 32.0f, dy = ((float)y - 31.5f) / 32.0f, d = sqrtf(dx * dx + dy * dy);
      float a = clampf(1.0f - d, 0.0f, 1.0f);
      px(x, y, rgba(255, 255, 255, (int)(a * a * 255.0f)));
    }
  begin(T_SHAFT); // light shaft: bright at the lamp, fading down and to the sides
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float half = 5.0f + 27.0f * (float)y / 63.0f, dx = fabsf((float)x - 31.5f) / half;
      float a = clampf(1.0f - dx, 0.0f, 1.0f) * (1.0f - (float)y / 64.0f);
      px(x, y, rgba(255, 255, 255, (int)(sqrtf(a) * a * 255.0f)));
    }
  begin(T_SPARK);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++) {
      float a = clampf(1.0f - fabsf((float)y - 31.5f) / 10.0f, 0.0f, 1.0f) * (float)x / 63.0f;
      px(x, y, rgba(255, 255, 255, (int)(a * 255.0f)));
    }
  begin(T_BAG); // a carrier bag on the wind
  rect(0, 0, 64, 64, 0x00FFFFFF);
  for (int y = 18; y < 60; y++)
    for (int x = 12; x < 52; x++)
      if (value_noise(x, y, 16, 194) > (x < 16 || x > 47 || y > 55 ? 0.5f : 0.05f))
        px(x, y, mul(rgba(226, 226, 220, 225), 0.8f + 0.25f * value_noise(x, y, 8, 195)));
  frame(18, 6, 8, 14, rgba(226, 226, 220, 225));
  frame(38, 6, 8, 14, rgba(226, 226, 220, 225));
  rect(22, 32, 20, 9, rgba(190, 34, 40, 230));
  begin(T_DOT);
  rect(0, 0, 64, 64, 0x00FFFFFF);
  circle(32, 32, 26, rgba(255, 255, 255, 255));
  begin(T_SOFTBOX); // HUD plate: opaque middle, a touch lighter at the top
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      px(x, y, rgba(255 - y, 255 - y, 255 - y, 255));
}

// ---------------------------------------------------------------------------
// Signs: 512x128, all of them light boxes (alpha 0 = shines)
// ---------------------------------------------------------------------------
static void lightbox(int x, int y, int w, int h, int r, int g, int b)
{
  for (int j = 0; j < h; j++)
    for (int i = 0; i < w; i++) { // tubes behind the plastic
      float f = 0.93f + 0.07f * sinf((float)(x + i) * 0.049f) - 0.05f * fabsf((float)j / (float)h - 0.5f);
      px(x + i, y + j, lit((int)((float)r * f), (int)((float)g * f), (int)((float)b * f)));
    }
}

static void sign_text(int x, int y, const char *s, int scale, uint32_t face, uint32_t shadow)
{
  text_px(x + scale / 2, y + scale / 2, s, scale, shadow);
  text_px(x, y, s, scale, face);
}

static void sign_age(int seed)
{
  for (int i = 0; i < 26; i++) {
    int x = (int)hash2(i, 1, seed) * 2, len = 10 + (int)hash2(i, 2, seed) % 50;
    for (int j = 0; j < len; j++)
      shade_rect(x, 4 + j, 2, 1, lerpf(0.86f, 1.0f, (float)j / (float)len));
  }
  frame(0, 0, 512, 128, rgb(52, 50, 50));
  frame(1, 1, 510, 126, rgb(84, 80, 78));
  for (int i = 0; i < 4; i++)
    rect(i % 2 ? 502 : 5, i / 2 ? 118 : 5, 4, 4, rgb(60, 58, 56));
}

static void paint_signs(void)
{
  begin(T_MAGNIT);
  lightbox(0, 0, 512, 128, 240, 238, 230);
  lightbox(0, 0, 512, 9, 206, 26, 38);
  lightbox(0, 104, 512, 24, 206, 26, 38);
  sign_text(88, 15, "МАГНИТ", 7, lit(206, 26, 38), lit(236, 190, 184));
  text_px(152, 110, "СЕМЕЙНЫЙ  МАГАЗИН", 1, lit(255, 240, 226));
  text_px(153, 110, "СЕМЕЙНЫЙ  МАГАЗИН", 1, lit(255, 240, 226));
  sign_age(401);
  begin(T_KRASNOE);
  lightbox(0, 0, 256, 128, 204, 24, 38);
  lightbox(256, 0, 256, 128, 242, 238, 230);
  sign_text(14, 40, "КРАСНОЕ", 4, lit(255, 246, 236), lit(130, 8, 20));
  sign_text(304, 40, "БЕЛОЕ", 4, lit(204, 24, 38), lit(214, 200, 190));
  for (int r = 30; r > 0; r--)
    circle(256, 64, r, r > 26 ? lit(255, 246, 236) : lit(120, 8, 22));
  sign_text(244, 46, "&", 3, lit(255, 246, 236), lit(70, 4, 12));
  text_px(24, 104, "ВИНО  ПИВО  ТАБАК", 1, lit(255, 220, 206));
  text_px(300, 104, "РАБОТАЕМ 24 ЧАСА", 1, lit(150, 20, 34));
  sign_age(402);
  begin(T_SVETOFOR);
  lightbox(0, 0, 512, 128, 26, 74, 48);
  rect(10, 12, 60, 104, rgb(18, 18, 20));
  frame(10, 12, 60, 104, rgb(90, 90, 92));
  circle(40, 32, 14, lit(236, 52, 42));
  circle(40, 64, 14, lit(244, 196, 40));
  circle(40, 96, 14, lit(64, 214, 86));
  sign_text(92, 22, "СВЕТОФОР", 6, lit(250, 250, 236), lit(8, 34, 20));
  text_px(118, 106, "МАГАЗИН НИЗКИХ ЦЕН ДЛЯ ВСЕЙ СЕМЬИ", 1, lit(244, 210, 70));
  sign_age(403);
  begin(T_KBWAY); // the way from Magnit: read it from the stairs, then turn right
  lightbox(0, 0, 512, 128, 204, 24, 38);
  lightbox(6, 6, 356, 116, 242, 238, 230);
  sign_text(22, 14, "КРАСНОЕ", 4, lit(204, 24, 38), lit(214, 200, 190));
  sign_text(22, 66, "И БЕЛОЕ", 4, lit(204, 24, 38), lit(214, 200, 190));
  text_px(262, 26, "ЧЕРЕЗ", 2, lit(40, 40, 44));
  text_px(262, 78, "АРКУ", 2, lit(40, 40, 44));
  for (int y = 0; y < 96; y++) {
    int half = 48 - abs(y - 48);
    rect(432, 16 + y, half * 4 / 3, 1, lit(255, 246, 236));
  }
  rect(376, 46, 58, 36, lit(255, 246, 236));
  sign_age(404);
}

static void paint_icons(void)
{
  static const uint32_t W = 0xFFFFFFFFu;
  ow = oh = 32;
  oy = ICON_TOP;
  ox = ICON_CROWBAR * 32;
  for (int i = 0; i < 20; i++)
    rect(6 + i, 26 - i, 3, 3, W);
  rect(22, 4, 7, 3, W);
  rect(27, 6, 3, 6, W);
  rect(4, 27, 4, 2, W);
  ox = ICON_EXTINGUISHER * 32;
  rect(9, 11, 12, 19, W);
  rect(11, 8, 8, 3, W);
  rect(13, 5, 4, 3, W);
  rect(10, 3, 13, 2, W);
  rect(21, 5, 2, 9, W);
  rect(22, 13, 5, 2, W);
  rect(26, 14, 3, 6, W);
  rect(11, 15, 8, 7, 0xFF000000u);
  ox = ICON_CART * 32;
  rect(2, 5, 6, 2, W);
  for (int i = 0; i < 12; i++)
    rect(6 + i / 3, 6 + i, 2, 1, W);
  for (int r = 0; r < 4; r++)
    rect(8 + r, 8 + r * 3, 20 - r * 2, 1, W);
  for (int c = 0; c < 6; c++)
    rect(10 + c * 3, 8, 1, 10, W);
  rect(27, 8, 2, 3, W);
  rect(9, 20, 17, 2, W);
  circle(12, 26, 3, W);
  circle(24, 26, 3, W);
  ox = ICON_FLASH * 32;
  rect(3, 13, 14, 7, W);
  rect(17, 10, 5, 13, W);
  line(25, 9, 30, 5, W);
  line(25, 16, 31, 16, W);
  line(25, 23, 30, 27, W);
  ox = ICON_MARK * 32; // hollow diamond
  for (int y = 0; y < 31; y++)
    for (int x = 0; x < 31; x++) {
      int m = abs(x - 15) + abs(y - 15);
      if (m <= 15 && m >= 11)
        px(x, y, W);
      else if (m <= 4)
        px(x, y, W);
    }
}

void atlas_paint(void)
{
  memset(atlas_px, 0, sizeof atlas_px);
  paint_walls();
  paint_facades();
  paint_floors();
  paint_metal();
  paint_props();
  paint_sprites();
  paint_signs();
  for (int gi = 0; gi < FONT8_COUNT; gi++) {
    const uint8_t *bits = glyph_bits(gi);
    for (int row = 0; row < GLYPH_H; row++)
      for (int col = 0; col < GLYPH_W; col++)
        atlas_px[(GLYPH_TOP + gi / 128 * GLYPH_H + row) * GAME_ATLAS_SIZE + gi % 128 * GLYPH_W + col] =
          bits[row] & (0x80 >> col) ? 0xFFFFFFFFu : 0x00FFFFFFu;
  }
  paint_icons();
}

const uint32_t *game_atlas(void) { return atlas_px; }
