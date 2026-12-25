// Screen overlay in 1280x720 pixels, y down. The look is a bootleg cartridge of
// the nineties: black bars, thin red lines, stamped capitals, toy colours.
// Glyphs are only ever scaled by whole numbers, so they stay crisp.
#include "world.h"
#include "version.h"
#include <stdio.h>

static Quads *out;

typedef struct {
  float r, g, b, a;
} Ink;
static const Ink PAPER = { 0.97f, 0.94f, 0.86f, 1 }, DIM = { 0.66f, 0.64f, 0.58f, 1 }, BLOOD = { 0.86f, 0.13f, 0.09f, 1 },
                 GOLD = { 1.0f, 0.80f, 0.30f, 1 }, INK = { 0.015f, 0.015f, 0.02f, 1 }, ACID = { 0.42f, 0.95f, 0.45f, 1 };

static Ink fade(Ink c, float a)
{
  c.a *= a;
  return c;
}

// Any four corners, clockwise from the top left; uv in texels.
static void quad(const float p[4][2], const float t[4][2], const Ink c[4])
{
  float pos[4][3], uv[4][2], col[4][4], n[4][3];
  for (int i = 0; i < 4; i++) {
    int j = 3 - i; // bottom left first, as everywhere
    pos[i][0] = p[j][0];
    pos[i][1] = p[j][1];
    pos[i][2] = 0.0f;
    uv[i][0] = t[j][0] / GAME_ATLAS_SIZE;
    uv[i][1] = t[j][1] / GAME_ATLAS_SIZE;
    col[i][0] = c[j].r;
    col[i][1] = c[j].g;
    col[i][2] = c[j].b;
    col[i][3] = c[j].a;
    memcpy(n[i], N_RAW, sizeof n[i]);
  }
  quad_add(out, pos, n, uv, col);
}

static void plain_uv(float t[4][2]) // the middle of an even white patch: colour comes from the ink alone
{
  int x, y, w, h;
  atlas_rect(T_DOT, &x, &y, &w, &h);
  for (int i = 0; i < 4; i++)
    t[i][0] = (float)x + 32.0f, t[i][1] = (float)y + 32.0f;
}

static void shape(float x0, float y0, float x1, float y1, float x2, float y2, float x3, float y3, Ink c)
{
  float t[4][2];
  plain_uv(t);
  quad((const float[4][2]){ { x0, y0 }, { x1, y1 }, { x2, y2 }, { x3, y3 } }, t, (const Ink[4]){ c, c, c, c });
}

static void rect(float x0, float y0, float x1, float y1, Ink c) { shape(x0, y0, x1, y0, x1, y1, x0, y1, c); }

static void shaded(float x0, float y0, float x1, float y1, Ink tl, Ink tr, Ink br, Ink bl)
{
  float t[4][2];
  plain_uv(t);
  quad((const float[4][2]){ { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } }, t, (const Ink[4]){ tl, tr, br, bl });
}

static void picture(float x0, float y0, float x1, float y1, int tx, int ty, int tw, int th, Ink c)
{
  float u0 = (float)tx, v0 = (float)ty, u1 = (float)(tx + tw), v1 = (float)(ty + th);
  quad((const float[4][2]){ { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } }, (const float[4][2]){ { u0, v0 }, { u1, v0 }, { u1, v1 }, { u0, v1 } },
       (const Ink[4]){ c, c, c, c });
}

static void icon(float x, float y, float size, int which, Ink c)
{
  int tx, ty;
  atlas_icon(which, &tx, &ty);
  picture(x, y, x + size, y + size, tx, ty, 32, 32, c);
}

static float text_width(const char *s, int scale) { return (float)(text_len(s) * GLYPH_W * scale); }

static void text(float x, float y, int scale, const char *s, Ink c)
{
  int cp;
  x = floorf(x);
  y = floorf(y);
  float w = (float)(GLYPH_W * scale), h = (float)(GLYPH_H * scale), drop = (float)scale;
  while ((cp = utf8_next(&s)) != 0) {
    if (cp != ' ') {
      int tx, ty;
      atlas_glyph(cp, &tx, &ty);
      picture(x + drop, y + drop, x + drop + w, y + drop + h, tx, ty, GLYPH_W, GLYPH_H, fade(INK, c.a * 0.9f));
      picture(x, y, x + w, y + h, tx, ty, GLYPH_W, GLYPH_H, c);
    }
    x += w;
  }
}

/* Bound user-authored labels by glyph count without splitting UTF-8. */
static void text_fit(float x,float y,int scale,float width,const char *s,Ink c)
{
  int count=(int)(width/(GLYPH_W*scale));
  if(text_len(s)<=count){text(x,y,scale,s,c);return;}
  if(count<=3)return;
  char buf[1024];const char *at=s;int n=0;
  while(*at && n<count-3){utf8_next(&at);n++;}
  size_t bytes=(size_t)(at-s);if(bytes>sizeof buf-4)return;
  memcpy(buf,s,bytes);memcpy(buf+bytes,"...",4);text(x,y,scale,buf,c);
}

static void text_mid(float x, float y, int scale, const char *s, Ink c) { text(x - text_width(s, scale) * 0.5f, y, scale, s, c); }
static void text_end(float x, float y, int scale, const char *s, Ink c) { text(x - text_width(s, scale), y, scale, s, c); }

static char *put(char *p, const char *s)
{
  while (*s)
    *p++ = *s++;
  *p = 0;
  return p;
}

static char *put_int(char *p, int v)
{
  char d[12];
  int n = 0;
  if (v < 0) {
    *p++ = '-';
    v = -v;
  }
  do
    d[n++] = (char)('0' + v % 10);
  while ((v /= 10) != 0);
  while (n)
    *p++ = d[--n];
  *p = 0;
  return p;
}

// ---------------------------------------------------------------------------
// Crosshair: a see-through ring with four ticks and a dot, dark-edged so it
// reads on snow-white fog and in the dark. It shows what the item would do.
// ---------------------------------------------------------------------------
#define CX 640.0f
#define CY 360.0f

// Part of a ring; angles in turns, clockwise from the top.
static void arc(float from, float to, float r0, float r1, int steps, Ink c)
{
  for (int i = 0; i < steps; i++) {
    float a = 6.2831853f * lerpf(from, to, (float)i / (float)steps), b = 6.2831853f * lerpf(from, to, (float)(i + 1) / (float)steps);
    float sa = sinf(a), ca = -cosf(a), sb = sinf(b), cb = -cosf(b);
    shape(CX + sa * r1, CY + ca * r1, CX + sb * r1, CY + cb * r1, CX + sb * r0, CY + cb * r0, CX + sa * r0, CY + ca * r0, c);
  }
}

static void ticks(float gap, float len, float half, Ink c)
{
  rect(CX - gap - len, CY - half, CX - gap, CY + half, c);
  rect(CX + gap, CY - half, CX + gap + len, CY + half, c);
  rect(CX - half, CY - gap - len, CX + half, CY - gap, c);
  rect(CX - half, CY + gap, CX + half, CY + gap + len, c);
}

static void crosshair(const HudState *h)
{
  const HandState *hand = h->hand;
  Ink c = fade(PAPER, 0.55f), dark = { 0, 0, 0, 0.32f };
  float gap = 9.0f + (h->moving ? 3.0f : 0.0f) + (hand->grounded ? 0.0f : 3.0f), len = 9.0f;
  if (hand->item == ITEM_CROWBAR) {
    gap = h->ready ? 7.0f : gap;
    c = h->ready ? fade(GOLD, 0.80f) : fade(PAPER, 0.45f);
    // Brackets close in on a surface that is within reach.
    float d = h->ready ? 20.0f : 26.0f, s = 9.0f;
    for (int i = 0; i < 4; i++) {
      float sx = i & 1 ? 1.0f : -1.0f, sy = i & 2 ? 1.0f : -1.0f, x = CX + sx * d, y = CY + sy * d;
      rect(fminf(x, x - sx * s) - 1, y - 2, fmaxf(x, x - sx * s) + 1, y + 2, fade(dark, 0.8f));
      rect(x - 2, fminf(y, y - sy * s) - 1, x + 2, fmaxf(y, y - sy * s) + 1, fade(dark, 0.8f));
      rect(fminf(x, x - sx * s), y - 1, fmaxf(x, x - sx * s), y + 1, c);
      rect(x - 1, fminf(y, y - sy * s), x + 1, fmaxf(y, y - sy * s), c);
    }
  } else if (hand->item == ITEM_EXTINGUISHER) {
    // The charge runs round the sight, where the eye already is.
    float p = clampf(hand->pressure / 100.0f, 0, 1);
    Ink full = p > 0.3f ? ACID : BLOOD;
    arc(0.14f, 0.86f, 25.0f, 32.0f, 22, fade(INK, 0.30f));
    if (p > 0.01f)
      arc(0.86f - 0.72f * p, 0.86f, 27.0f, 30.0f, 22, fade(full, hand->spraying ? 0.85f : 0.55f));
  } else if (hand->item == ITEM_CART) {
    float p = clampf(hand->speed / 11.0f, 0, 1);
    arc(0.625f, 1.375f, 25.0f, 32.0f, 22, fade(INK, 0.30f));
    if (p > 0.02f)
      arc(0.625f, 0.625f + 0.75f * p, 27.0f, 30.0f, 22, fade(h->ready ? GOLD : PAPER, 0.7f));
    float a = 6.2831853f * (0.625f + 0.75f * 7.0f / 11.0f), s = sinf(a), k = -cosf(a); // from here on boards give way
    shape(CX + s * 23 - k * 1.5f, CY + k * 23 + s * 1.5f, CX + s * 35 - k * 1.5f, CY + k * 35 + s * 1.5f, CX + s * 35 + k * 1.5f, CY + k * 35 - s * 1.5f,
          CX + s * 23 + k * 1.5f, CY + k * 23 - s * 1.5f, fade(BLOOD, 0.9f));
  }
  ticks(gap - 1.0f, len + 2.0f, 2.5f, dark);
  ticks(gap, len, 1.0f, c);
  rect(CX - 3, CY - 3, CX + 3, CY + 3, dark);
  rect(CX - 2, CY - 2, CX + 2, CY + 2, fade(c, 1.25f));
}

// ---------------------------------------------------------------------------
// Marker over the next place to go
// ---------------------------------------------------------------------------
static void marker(const HudState *h)
{
  if (!h->target || h->won || h->msg_timer > 1e8f)
    return;
  const View *v = h->view;
  float d[3] = { h->target[0] - v->eye[0], h->target[1] - v->eye[1], h->target[2] - v->eye[2] };
  float x = dot3(d, v->right), y = dot3(d, v->up), z = dot3(d, v->fwd);
  float f = 360.0f / tanf(0.5f), sx, sy;
  bool off = false, below = true; // where the distance goes: clear of the arrow
  if (z > 0.2f) {
    sx = CX + x / z * f;
    sy = CY - y / z * f;
    off = sx < 90 || sx > 1190 || sy < 110 || sy > 600;
  } else {
    off = true;
    sx = sy = 0;
  }
  float a = clampf((h->target_dist - 1.5f) / 2.5f, 0.0f, 1.0f) * 0.80f;
  if (a <= 0.02f)
    return;
  char buf[24];
  put(put_int(buf, (int)(h->target_dist + 0.5f)), " М");
  if (off) {
    // On the edge of an ellipse, with an arrow to turn by.
    float dx = x, dy = -y;
    if (z < 0.2f)
      dy = fabsf(y) < fabsf(z) ? 0.35f * fabsf(z) : dy; // behind: low on the side it is nearer to
    float l = hypotf(dx, dy);
    if (l < 1e-4f)
      dx = 1, l = 1;
    dx /= l;
    dy /= l;
    below = dy < 0.5f;
    sx = CX + dx * 500.0f;
    sy = CY + dy * 200.0f;
    float tx = sx + dx * 38.0f, ty = sy + dy * 38.0f, px = -dy, py = dx;
    shape(tx + px * 14 - dx * 15, ty + py * 14 - dy * 15, tx, ty, tx, ty, tx - px * 14 - dx * 15, ty - py * 14 - dy * 15, fade(GOLD, a));
  }
  float pulse = 1.0f + 0.08f * sinf(h->elapsed * 4.0f), s = 16.0f * pulse;
  icon(sx - s + 2, sy - s + 2, s * 2, ICON_MARK, fade(INK, a * 0.6f));
  icon(sx - s, sy - s, s * 2, ICON_MARK, fade(GOLD, a));
  text_mid(sx, below ? sy + 20 : sy - 44, 2, buf, fade(PAPER, a));
}

// ---------------------------------------------------------------------------
// Panels
// ---------------------------------------------------------------------------
static void bar_line(float y, Ink c) // the red line, with the notches of a cheap printing plate
{
  rect(0, y, 1280, y + 3, c);
  for (int i = 0; i < 32; i++)
    rect(40.0f * (float)i, y, 40.0f * (float)i + 2, y + 3, fade(INK, 0.55f));
}

static float button(float x, float y, const char *letter, Ink c)
{
  float w = text_width(letter, 2) + 12;
  rect(x + 2, y, x + w - 2, y + 28, c);
  rect(x, y + 2, x + w, y + 26, c);
  rect(x + 2, y + 2, x + w - 2, y + 5, fade(PAPER, 0.35f * c.a));
  text(x + 6, y + 2, 2, letter, fade(PAPER, c.a));
  return x + w + 8;
}

static const Ink BTN_A = { 0.20f, 0.48f, 0.16f, 1 }, BTN_X = { 0.12f, 0.28f, 0.60f, 1 }, BTN_Y = { 0.66f, 0.46f, 0.08f, 1 },
                 BTN_L = { 0.32f, 0.32f, 0.34f, 1 };

static void controls(float a)
{
  static const struct {
    const char *key, *what;
    const Ink *ink;
  } row[] = { { "A", "ПРЫЖОК", &BTN_A }, { "X", "ДЕЙСТВИЕ", &BTN_X }, { "Y", "СМЕНИТЬ", &BTN_Y }, { "LB", "ФОНАРЬ", &BTN_L }, { "START", "КАРТЫ", &BTN_L } };
  float w = 0;
  enum { N = sizeof row / sizeof row[0] };
  for (int i = 0; i < N; i++)
    w += text_width(row[i].key, 2) + 20 + text_width(row[i].what, 2) + (i < N - 1 ? 28.0f : 0.0f);
  float x = 640 - w * 0.5f, y = 82;
  rect(x - 18, y - 6, x + w + 18, y + 34, fade(INK, 0.62f * a));
  rect(x - 18, y + 34, x + w + 18, y + 36, fade(BLOOD, 0.8f * a));
  for (int i = 0; i < N; i++) {
    x = button(x, y, row[i].key, fade(*row[i].ink, a));
    text(x, y + 2, 2, row[i].what, fade(PAPER, 0.9f * a));
    x += text_width(row[i].what, 2) + 28;
  }
}

static void item_panel(const HudState *h)
{
  static const int icons[4] = { ICON_NONE, ICON_CROWBAR, ICON_EXTINGUISHER, ICON_CART };
  const HandState *hand = h->hand;
  const float x = 64, y = 632;
  rect(x, y, x + 60, y + 60, fade((Ink){ 0.16f, 0.13f, 0.12f, 1 }, 1));
  rect(x, y, x + 60, y + 2, BLOOD);
  rect(x, y + 58, x + 60, y + 60, BLOOD);
  rect(x, y, x + 2, y + 60, BLOOD);
  rect(x + 58, y, x + 60, y + 60, BLOOD);
  if (hand->item == ITEM_NONE) {
    text_mid(x + 30, y + 12, 3, "—", DIM);
    text(x + 76, y - 5, 3, "РУКИ ПУСТЫ", DIM);
    text(x + 76, y + 37, 2, "ИЩИ ЛОМ И ОГНЕТУШИТЕЛЬ", fade(DIM, 0.9f));
    return;
  }
  // 32 px art doubled would not fit the frame's line; shown at 1.5 it stays even enough.
  float s = 48;
  icon(x + 6 + 2, y + 6 + 2, s, icons[hand->item], fade(INK, 0.8f));
  icon(x + 6, y + 6, s, icons[hand->item], hand->item == ITEM_EXTINGUISHER ? (Ink){ 1, 0.36f, 0.26f, 1 } : PAPER);
  text(x + 76, y - 5, 3, h->item_name, PAPER);
  float tx = button(x + 76, y + 35, "X", BTN_X);
  if (hand->item == ITEM_EXTINGUISHER) {
    text(tx, y + 37, 2, "ДЕРЖИ — ЛЕТИ", fade(PAPER, 0.8f));
    tx += text_width("ДЕРЖИ — ЛЕТИ", 2) + 24;
    // Pressure in toy blocks, as on a battery tester.
    float p = clampf(hand->pressure / 100.0f, 0, 1);
    rect(tx - 4, y + 34, tx + 196, y + 62, INK);
    rect(tx - 4, y + 34, tx + 196, y + 36, fade(BLOOD, 0.8f));
    rect(tx - 4, y + 60, tx + 196, y + 62, fade(BLOOD, 0.8f));
    for (int i = 0; i < 12; i++) {
      float on = clampf(p * 12.0f - (float)i, 0, 1), bx = tx + 16.0f * (float)i;
      Ink c = i < 3 ? BLOOD : (i < 6 ? GOLD : ACID);
      rect(bx, y + 40, bx + 13, y + 56, fade(c, 0.14f));
      if (on > 0.02f) {
        rect(bx, y + 40, bx + 13 * on, y + 56, fade(c, 0.95f));
        rect(bx, y + 40, bx + 13 * on, y + 43, fade(PAPER, 0.35f));
      }
    }
  } else {
    text(tx, y + 37, 2, hand->item == ITEM_CROWBAR ? "БЕЙ СТЕНУ ИЛИ ПОЛ — РЫВОК" : "ДЕРЖИ — РАЗГОН, ТАРАНЬ ДОСКИ", fade(PAPER, 0.8f));
  }
}

static void progress(const HudState *h) // where on the climb: a square per checkpoint, and the height
{
  char buf[48];
  put(put_int(put(buf, "ВЫСОТА "), (int)floorf(h->height + 0.5f)), " М");
  text_end(1216, 630, 3, buf, PAPER);
  const float s = 18, gap = 8;
  float x = 1216 - (float)h->checkpoints * (s + gap) + gap, y = 672;
  text_end(x - 14, y - 3, 2, "ТОЧКИ", DIM);
  for (int i = 0; i < h->checkpoints; i++, x += s + gap) {
    rect(x, y, x + s, y + s, fade(i <= h->checkpoint ? BLOOD : DIM, i <= h->checkpoint ? 1.0f : 0.5f));
    rect(x + 2, y + 2, x + s - 2, y + s - 2, INK);
    if (i <= h->checkpoint)
      rect(x + 4, y + 4, x + s - 4, y + s - 4, i == h->checkpoint ? GOLD : BLOOD);
  }
}

static void message(const HudState *h)
{
  if (h->msg_timer <= 0.0f || !h->msg)
    return;
  float a = clampf(h->msg_timer * 3.0f, 0, 1), open = clampf(h->msg_age * 7.0f, 0, 1);
  float w = (text_width(h->msg, 3) * 0.5f + 34) * (0.55f + 0.45f * open), y = 196;
  rect(640 - w, y, 640 + w, y + 60, fade(INK, 0.80f * a));
  rect(640 - w, y, 640 + w, y + 3, fade(BLOOD, a));
  rect(640 - w, y + 57, 640 + w, y + 60, fade(BLOOD, a));
  if (open > 0.7f)
    text_mid(640, y + 12, 3, h->msg, fade(h->msg_red ? (Ink){ 1.0f, 0.30f, 0.22f, 1 } : PAPER, a));
}

static void ending(const HudState *h)
{
  float a = clampf((h->won_time - 1.2f) * 0.9f, 0, 1);
  if (a <= 0.0f)
    return;
  rect(230, 196, 1050, 452, fade(INK, 0.78f * a));
  rect(230, 196, 1050, 200, fade(BLOOD, a));
  rect(230, 448, 1050, 452, fade(BLOOD, a));
  rect(238, 206, 1042, 208, fade(BLOOD, 0.5f * a));
  rect(238, 440, 1042, 442, fade(BLOOD, 0.5f * a));
  text_mid(640, 228, 4, "ТЫ УШЁЛ НА ЭЛЕКТРИЧКЕ", fade(PAPER, a));
  int s = (int)(h->elapsed - h->won_time);
  char buf[96], *p = put(buf, "ВРЕМЯ ");
  p = put_int(p, s / 60);
  p = put(p, s % 60 < 10 ? ":0" : ":");
  p = put_int(p, s % 60);
  p = put(p, "    ПАДЕНИЙ ");
  put_int(p, h->deaths);
  text_mid(640, 304, 3, buf, fade(GOLD, a));
  text_mid(640, 376, 2, "КОНЕЦ. СПАСИБО ЗА ИГРУ!", fade(DIM, a));
  if (fmodf(h->elapsed, 1.0f) < 0.62f)
    text_mid(640, 406, 2, "СТАРТ — КАРТЫ / ЗАНОВО", fade(PAPER, a));
}

void hud_draw(Quads *q, const HudState *h)
{
  out = q;
  // Tired cathode corners.
  const Ink none = { 0, 0, 0, 0 }, dark = { 0, 0, 0, 0.34f };
  shaded(0, 60, 260, 360, dark, none, none, none);
  shaded(1020, 60, 1280, 360, none, dark, none, none);
  shaded(1020, 360, 1280, 612, none, none, dark, none);
  shaded(0, 360, 260, 612, none, none, none, dark);

  marker(h);
  if (!h->won)
    crosshair(h);

  // Bars.
  const Ink top = { 0.02f, 0.02f, 0.025f, 0.97f }, low = { 0.075f, 0.065f, 0.065f, 0.95f };
  shaded(0, 0, 1280, 64, top, top, low, low);
  bar_line(64, BLOOD);
  shaded(0, 616, 1280, 720, low, low, top, top);
  bar_line(613, BLOOD);

  float objective_width=text_width(h->objective,2);
  const char *hint=h->hint&&!h->won?h->hint:"";
  bool wrap=160+objective_width+(*hint?56+text_width(hint,2):0)>1048;
  text(64,wrap?14:26,2,"ЦЕЛЬ:",BLOOD);
  text_fit(160,wrap?14:26,2,888,h->objective,PAPER);
  if(*hint){
    if(wrap){icon(138,44,12,ICON_MARK,GOLD);text_fit(160,44,1,888,hint,GOLD);}
    else {float x=fmaxf(700-text_width(hint,2)*0.5f,160+objective_width+56);icon(x-32,26,24,ICON_MARK,GOLD);text(x,26,2,hint,GOLD);}
  }
  icon(1080, 22, 32, ICON_FLASH, h->flash ? GOLD : fade(DIM, 0.55f));
  text_end(1216, 26, 2, "ФОНАРЬ", h->flash ? GOLD : fade(DIM, 0.55f));

  float map_width=fmaxf(text_width(game_current_map(),1),320);
  rect(1208-map_width,124,1224,164,fade(INK,0.68f));
  text_end(1216,128,1,game_current_map(),PAPER);
  text_end(1216,146,1,game_current_path()[0]?"PMAP / START: МЕНЮ КАРТ":"ВСТРОЕННАЯ / START: МЕНЮ КАРТ",DIM);

  item_panel(h);
  progress(h);
  if (h->elapsed < 22.0f && !h->won)
    controls(clampf((22.0f - h->elapsed) * 0.8f, 0, 1));
  if (h->won)
    ending(h);
  else
    message(h);
}


void hud_map_menu(Quads *q,const LevelCatalog *catalog,int selected,const char *msg,bool loading)
{
  out=q;
  rect(0,0,1280,720,(Ink){0.015f,0.02f,0.03f,0.82f});
  rect(168,90,1112,630,(Ink){0.04f,0.05f,0.065f,0.98f});
  rect(168,90,1112,94,GOLD);
  text(208,120,3,"ВЫБОР КАРТЫ",PAPER);
  text(208,167,1,"КАРТЫ: levels/*.pmap  |  НОВЫЕ КАРТЫ НЕ ТРЕБУЮТ ПЕРЕСБОРКИ XEX",DIM);
  int first=selected>6?selected-6:0;
  if(first>catalog->count-8)first=catalog->count>8?catalog->count-8:0;
  for(int i=first;i<catalog->count && i<first+8;i++){
    float y=207+(float)(i-first)*36;
    if(i==selected)rect(194,y-6,1088,y+26,(Ink){0.24f,0.18f,0.09f,1});
    text(212,y,2,i==selected?">":" ",GOLD);
    text_fit(244,y,2,828,catalog->maps[i].name,i==selected?GOLD:PAPER);
  }
  if(loading)text(208,510,2,"ЗАГРУЗКА...",GOLD);
  else if(msg && *msg){
    /* Bounded lines keep a file error inside the panel. */
    char part[104];size_t len=strlen(msg);int row=0;
    for(size_t at=0;at<len && row<3;row++){
      size_t take=len-at<100?len-at:100;
      while(take && ((unsigned char)msg[at+take]&0xc0)==0x80)take--;
      if(!take)break;
      memcpy(part,msg+at,take);part[take]=0;text(208,510+(float)row*15,1,part,BLOOD);at+=take;
    }
  }
  if(catalog->count>0)text_fit(208,554,1,880,catalog->maps[selected].path[0]?catalog->maps[selected].path:"[ВСТРОЕННАЯ КАМПАНИЯ, НЕ ВНЕШНИЙ PMAP]",DIM);
  text(208,578,1,"ВВЕРХ/ВНИЗ: ВЫБРАТЬ   A: ЗАГРУЗИТЬ   B/START: НАЗАД   X: К ТОЧКЕ/ЗАНОВО   Y: ОБНОВИТЬ",DIM);
  text(208,600,1,"ТЕКУЩАЯ:",DIM);text(288,600,1,game_current_map(),PAPER);
}

/* Developer overlay: no inspector or alternate world render modes. */
static bool debug_show = true, debug_has_sample;
static GameDebugStats debug_stats;
static float debug_average_ms;
void game_debug_show(bool show) { debug_show = show; }
bool game_debug_visible(void) { return debug_show; }
void game_debug_sample(const GameDebugStats *s) {
  if (!s || !isfinite(s->frame_ms) || s->frame_ms <= 0 ||
      !isfinite(s->logic_ms) || s->logic_ms < 0 ||
      !isfinite(s->build_ms) || s->build_ms < 0 ||
      !isfinite(s->submit_ms) || s->submit_ms < 0) return;
  debug_average_ms = debug_has_sample ? lerpf(debug_average_ms,s->frame_ms,fminf(s->frame_ms/500.0f,1.0f)) : s->frame_ms;
  debug_stats = *s; debug_has_sample = true;
}
bool game_debug_stats(GameDebugStats *s) {
  if (s) *s = debug_stats;
  return debug_has_sample;
}
void hud_debug(Quads *q) {
  out = q; char line[128]; GameMesh mesh; game_world_mesh(&mesh);
  rect(56,174,512,296,(Ink){.01f,.018f,.023f,.90f});
  rect(56,174,60,296,ACID);
  text(72,184,1,"DEBUG " PANELKA_VERSION "   L3+R3: HIDE / SHOW",ACID);
  if (debug_has_sample) {
    snprintf(line,sizeof line,"%.1f FPS (AVG)   FRAME %.2f MS",1000.0/(double)debug_average_ms,(double)debug_stats.frame_ms);
    text(72,204,1,line,PAPER);
    snprintf(line,sizeof line,"CPU LOGIC %.2f  BUILD %.2f  SUBMIT %.2f",(double)debug_stats.logic_ms,(double)debug_stats.build_ms,(double)debug_stats.submit_ms);
    text(72,222,1,line,PAPER);
    snprintf(line,sizeof line,"DRAWS %u   SUBMITTED TRIANGLES %u",(unsigned)debug_stats.draw_calls,(unsigned)debug_stats.triangles);
    text(72,240,1,line,PAPER);
  } else text(72,208,1,"WAITING FOR BACKEND PERFORMANCE SAMPLE",DIM);
  snprintf(line,sizeof line,"WORLD QUADS %u / %u   PS1 RGB555 + DITHER",(unsigned)(mesh.vert_count/4),(unsigned)GAME_WORLD_MAX_QUADS);
  text(72,258,1,line,DIM);
  text(72,278,1,"PREVIOUS SUBMITTED FRAME / CPU, NOT GPU TIME",DIM);
}
