// Models of the three items, built from code: seen in the hands and lying in
// the world. In the hands they are drawn at a fraction of their size right in
// front of the eye, which looks the same but never sticks into a wall.
#include "world.h"

// A pen draws parts in its own space: x right, y up, z forward, metres.
typedef struct {
  Quads *q;
  float o[3], x[3], y[3], z[3];
  float light[3], key[3], half_way[3];
  float viewer[3], from[3]; // the eye in world space, and in the pen's own
  bool raw; // viewmodel: no fog, no flashlight in the shader
} Pen;

static void to_world(const Pen *p, float x, float y, float z, float out[3])
{
  for (int k = 0; k < 3; k++)
    out[k] = p->o[k] + p->x[k] * x + p->y[k] * y + p->z[k] * z;
}

static void turn(const Pen *p, const float n[3], float out[3])
{
  for (int k = 0; k < 3; k++)
    out[k] = p->x[k] * n[0] + p->y[k] * n[1] + p->z[k] * n[2];
  norm3(out);
}

// To be called whenever a pen has been placed.
static void find_viewer(Pen *p)
{
  float d[3] = { p->viewer[0] - p->o[0], p->viewer[1] - p->o[1], p->viewer[2] - p->o[2] }, inv = 1.0f / dot3(p->x, p->x);
  p->from[0] = dot3(d, p->x) * inv;
  p->from[1] = dot3(d, p->y) * inv;
  p->from[2] = dot3(d, p->z) * inv;
}

// Moved to (x,y,z), then turned: about y (yaw, + = right), x (pitch, + = up), z (roll, + = clockwise).
static Pen pen_at(const Pen *p, float x, float y, float z, float yaw, float pitch, float roll)
{
  Pen r = *p;
  to_world(p, x, y, z, r.o);
  float cy = cosf(yaw), sy = sinf(yaw), cp = cosf(pitch), sp = sinf(pitch), cr = cosf(roll), sr = sinf(roll);
  float zz[3] = { sy * cp, sp, cy * cp };
  float x0[3] = { cy, 0, -sy };
  float y0[3] = { -sy * sp, cp, -cy * sp };
  float xx[3], yy[3];
  for (int k = 0; k < 3; k++) {
    xx[k] = x0[k] * cr - y0[k] * sr;
    yy[k] = y0[k] * cr + x0[k] * sr;
  }
  for (int k = 0; k < 3; k++) {
    r.x[k] = p->x[k] * xx[0] + p->y[k] * xx[1] + p->z[k] * xx[2];
    r.y[k] = p->x[k] * yy[0] + p->y[k] * yy[1] + p->z[k] * yy[2];
    r.z[k] = p->x[k] * zz[0] + p->y[k] * zz[1] + p->z[k] * zz[2];
  }
  find_viewer(&r);
  return r;
}

typedef struct {
  int tex;
  float r, g, b, gloss;
} Mat;

static void shade(const Pen *p, const Mat *m, const float n[3], float out[4])
{
  float d = dot3(n, p->key), s = clampf(dot3(n, p->half_way), 0.0f, 1.0f);
  s = s * s;
  s = s * s;
  s = s * s * s; // ^12
  float f = 0.42f + 0.62f * clampf(d * 0.75f + 0.25f, 0.0f, 1.0f) + m->gloss * s;
  out[0] = m->r * f * p->light[0];
  out[1] = m->g * f * p->light[1];
  out[2] = m->b * f * p->light[2];
  out[3] = 1.0f;
}

// One quad: points and normals in pen space, uv as fractions of the tile.
static void part(const Pen *p, const float pt[4][3], const float n[4][3], const float uv[4][2], const Mat *m)
{
  // The models are closed: what looks away from the viewer cannot be seen.
  bool away = true;
  for (int i = 0; i < 4 && away; i++)
    away = (pt[i][0] - p->from[0]) * n[i][0] + (pt[i][1] - p->from[1]) * n[i][1] + (pt[i][2] - p->from[2]) * n[i][2] > 0.0f;
  if (away)
    return;
  float w[4][3], nn[4][3], t[4][2], c[4][4];
  int tx, ty, tw, th;
  atlas_rect(m->tex, &tx, &ty, &tw, &th);
  for (int i = 0; i < 4; i++) {
    to_world(p, pt[i][0], pt[i][1], pt[i][2], w[i]);
    turn(p, n[i], nn[i]);
    shade(p, m, nn[i], c[i]);
    if (p->raw)
      memcpy(nn[i], N_RAW, sizeof N_RAW);
    t[i][0] = ((float)tx + 0.5f + clampf(uv[i][0], 0, 1) * ((float)tw - 1.0f)) / GAME_ATLAS_SIZE;
    t[i][1] = ((float)ty + 0.5f + (1.0f - clampf(uv[i][1], 0, 1)) * ((float)th - 1.0f)) / GAME_ATLAS_SIZE;
  }
  quad_add(p->q, w, nn, t, c);
}

// Six-sided bar from a to b: wide along `side`, w0 x h0 at a, w1 x h1 at b.
static void bar(const Pen *p, const float a[3], const float b[3], const float side[3], float w0, float h0, float w1,
                float h1, const Mat *m)
{
  float d[3] = { b[0] - a[0], b[1] - a[1], b[2] - a[2] }, s[3], u[3];
  float len = norm3(d);
  cross3(d, side, u);
  norm3(u);
  cross3(u, d, s);
  float c[8][3]; // bit 0: end, bit 1: +u, bit 2: +s
  for (int i = 0; i < 8; i++)
    for (int k = 0; k < 3; k++)
      c[i][k] = (i & 1 ? b[k] : a[k]) + u[k] * (i & 1 ? h1 : h0) * (i & 2 ? 0.5f : -0.5f) +
                s[k] * (i & 1 ? w1 : w0) * (i & 4 ? 0.5f : -0.5f);
  static const uint8_t f[6][4] = { { 2, 3, 7, 6 }, { 0, 1, 5, 4 }, { 4, 5, 7, 6 }, { 0, 1, 3, 2 }, { 1, 3, 7, 5 }, { 0, 2, 6, 4 } };
  float l = len * 8.0f, uv[4][2] = { { 0, 0 }, { l, 0 }, { l, 0.5f }, { 0, 0.5f } }; // 12 cm of a part = one tile
  for (int i = 0; i < 6; i++) {
    float quad[4][3], n[4][3];
    for (int j = 0; j < 4; j++) {
      memcpy(quad[j], c[f[i][j]], sizeof quad[j]);
      for (int k = 0; k < 3; k++)
        n[j][k] = i < 2 ? u[k] * (i ? -1.0f : 1.0f) : i < 4 ? s[k] * (i == 3 ? -1.0f : 1.0f) : d[k] * (i == 5 ? -1.0f : 1.0f);
    }
    part(p, quad, n, uv, m);
  }
}

static void box(const Pen *p, float x, float y, float z, float hx, float hy, float hz, const Mat *m)
{
  bar(p, V3(x, y, z - hz), V3(x, y, z + hz), V3(1, 0, 0), hx * 2, hy * 2, hx * 2, hy * 2, m);
}

// Solid of revolution about y: profile of (radius, y), bottom to top. a0..a1
// limits it to a sector (turns), with the tile once across.
static void lathe(const Pen *p, const float (*pr)[2], int n, int sides, float a0, float a1, float around, const Mat *m)
{
  float total = 1e-6f, at = 0.0f;
  for (int i = 1; i < n; i++)
    total += hypotf(pr[i][0] - pr[i - 1][0], pr[i][1] - pr[i - 1][1]);
  for (int i = 0; i + 1 < n; i++) {
    float dr = pr[i + 1][0] - pr[i][0], dy = pr[i + 1][1] - pr[i][1], len = hypotf(dr, dy);
    if (len < 1e-6f)
      continue;
    float v0 = at / total, v1 = (at + len) / total;
    at += len;
    // Normals of the two rings: averaged with the neighbour where the bend is soft.
    float nr[2] = { dy / len, dy / len }, ny[2] = { -dr / len, -dr / len };
    for (int e = 0; e < 2; e++) {
      int j = e ? i + 1 : i - 1;
      if (j < 0 || j + 1 >= n)
        continue;
      float r2 = pr[j + 1][0] - pr[j][0], y2 = pr[j + 1][1] - pr[j][1], l2 = hypotf(r2, y2);
      if (l2 > 1e-6f && (dr * r2 + dy * y2) / (len * l2) > 0.6f)
        nr[e] = dy / len + y2 / l2, ny[e] = -dr / len - r2 / l2;
    }
    for (int s = 0; s < sides; s++) {
      float quad[4][3], nn[4][3], uv[4][2];
      for (int j = 0; j < 4; j++) {
        int e = j >= 2, sj = s + (j == 1 || j == 2);
        float t = (float)sj / (float)sides, a = 6.2831853f * lerpf(a0, a1, t), c = sinf(a), q = -cosf(a);
        quad[j][0] = pr[i + e][0] * c;
        quad[j][1] = pr[i + e][1];
        quad[j][2] = pr[i + e][0] * q;
        nn[j][0] = nr[e] * c;
        nn[j][1] = ny[e];
        nn[j][2] = nr[e] * q;
        float u = t * around;
        uv[j][0] = around > 1.0f ? u - floorf((float)s / (float)sides * around) : u;
        uv[j][1] = e ? v1 : v0;
      }
      part(p, quad, nn, uv, m);
    }
  }
}

// Tube swept along a path; flat squeezes a point's section to that share of its height.
static void sweep(const Pen *p, const float (*pt)[3], const float *r, const float *flat, int n, int sides,
                  const float side[3], const Mat *m)
{
  float ring[2][13][3], nor[2][13][3], v = 0.0f;
  for (int i = 0; i < n; i++) {
    float d[3], s[3], u[3];
    const float *a = pt[i ? i - 1 : 0], *b = pt[i + 1 < n ? i + 1 : n - 1];
    for (int k = 0; k < 3; k++)
      d[k] = b[k] - a[k];
    norm3(d);
    cross3(d, side, u);
    norm3(u);
    cross3(u, d, s);
    memcpy(ring[0], ring[1], sizeof ring[0]);
    memcpy(nor[0], nor[1], sizeof nor[0]);
    for (int j = 0; j <= sides; j++) {
      float ang = 6.2831853f * ((float)j + 0.5f) / (float)sides, cs = cosf(ang), sn = sinf(ang), f = flat ? flat[i] : 1.0f;
      for (int k = 0; k < 3; k++) {
        ring[1][j][k] = pt[i][k] + s[k] * cs * r[i] + u[k] * sn * r[i] * f;
        nor[1][j][k] = s[k] * cs * f + u[k] * sn;
      }
    }
    if (i == 0)
      continue;
    float len = hypotf(hypotf(pt[i][0] - pt[i - 1][0], pt[i][1] - pt[i - 1][1]), pt[i][2] - pt[i - 1][2]) * 8.0f;
    if (v + len > 1.0f)
      v = 0.0f;
    for (int j = 0; j < sides; j++) {
      float quad[4][3], nn[4][3];
      const float uv[4][2] = { { v, (float)j / (float)sides }, { v + len, (float)j / (float)sides },
                               { v + len, (float)(j + 1) / (float)sides }, { v, (float)(j + 1) / (float)sides } };
      memcpy(quad[0], ring[0][j], 12);
      memcpy(quad[1], ring[1][j], 12);
      memcpy(quad[2], ring[1][j + 1], 12);
      memcpy(quad[3], ring[0][j + 1], 12);
      memcpy(nn[0], nor[0][j], 12);
      memcpy(nn[1], nor[1][j], 12);
      memcpy(nn[2], nor[1][j + 1], 12);
      memcpy(nn[3], nor[0][j + 1], 12);
      part(p, quad, nn, uv, m);
    }
    v += len;
  }
}

static const Mat RED = { T_RED, 1.35f, 0.92f, 0.86f, 1.1f }, STEEL = { T_STEEL, 0.95f, 0.96f, 1.0f, 1.3f },
                 BLACK = { T_RUBBER, 1.5f, 1.5f, 1.55f, 0.6f }, BRASS = { T_BRASS, 1.1f, 1.0f, 0.9f, 1.3f },
                 PLASTIC = { T_RUBBER, 1.0f, 1.0f, 1.0f, 0.4f }, GLOVE = { T_GLOVE, 1.0f, 0.98f, 0.92f, 0.0f },
                 SLEEVE = { T_SLEEVE, 1.15f, 1.15f, 1.1f, 0.0f }, LABEL = { T_LABEL, 1.05f, 1.02f, 0.96f, 0.3f },
                 GAUGE = { T_GAUGE, 1.15f, 1.15f, 1.1f, 0.4f }, TOOL = { T_CHIPPED, 1.15f, 1.05f, 1.0f, 1.2f },
                 WIRE = { T_STEEL, 1.1f, 1.12f, 1.15f, 1.0f }, GRIP = { T_PADDLE, 1.25f, 0.9f, 0.9f, 0.7f },
                 RUBBER = { T_TYRE, 1.0f, 1.0f, 1.0f, 0.2f }, BRICKS = { T_BRICK, 1.0f, 1.0f, 1.0f, 0.0f },
                 TAPE = { T_RUBBER, 0.9f, 1.0f, 1.25f, 0.2f };

// A gloved hand closed round a bar of radius r that runs along the bar pen's x,
// the forearm leaving towards `arm` (in the space of the pen `body`). The hand
// is turned round the bar so that the wrist stays straight. thumb: +1 when the
// index finger is at the bar's -x end, -1 when it is at +x.
static void fist(const Pen *body, const Pen *on, float r, float thumb, const float arm[3])
{
  static const float X[3] = { 1, 0, 0 };
  float way[3], a[3];
  turn(body, arm, way);
  for (int k = 0; k < 3; k++)
    a[k] = k == 0 ? dot3(way, on->x) : (k == 1 ? dot3(way, on->y) : dot3(way, on->z));
  Pen pen = pen_at(on, 0, 0, 0, 0, -2.498f - atan2f(a[2], a[1]), 0);
  const Pen *p = &pen;
  a[0] = dot3(way, p->x);
  a[1] = dot3(way, p->y);
  a[2] = dot3(way, p->z);
  norm3(a);
  // Fingers: rounded, over the bar from behind and in underneath.
  for (int f = 0; f < 4; f++) {
    enum { N = 8 };
    static const float length[4] = { 3.55f, 3.85f, 3.75f, 3.35f }, thick[4] = { 0.0105f, 0.0110f, 0.0106f, 0.0094f };
    float pt[N][3], rs[N], fr = thick[f], ring = r + fr * 0.93f;
    for (int i = 0; i < N; i++) {
      float t = (float)i / (N - 1), an = 2.95f - length[f] * t;
      float knuckle = 0.0035f * (i == 1 ? 1.0f : (i == 4 ? 0.5f : 0.0f));
      pt[i][0] = (-0.0315f + 0.0208f * (float)f) * thumb;
      pt[i][1] = (ring + knuckle) * sinf(an);
      pt[i][2] = (ring + knuckle) * cosf(an);
      rs[i] = fr * (i == 0 ? 1.05f : (i == N - 1 ? 0.45f : (i == 1 ? 1.1f : 1.0f - 0.12f * t)));
    }
    sweep(p, pt, rs, NULL, N, 6, X, &GLOVE);
  }
  // Back of the hand and palm, narrowing to the wrist.
  float ko = r + 0.010f, k0[3] = { 0, ko * sinf(2.72f), ko * cosf(2.72f) };
  float hand[5][3];
  static const float along[5] = { -0.008f, 0.018f, 0.050f, 0.085f, 0.110f };
  static const float wide[5] = { 0.040f, 0.0435f, 0.041f, 0.032f, 0.031f }, flat[5] = { 0.30f, 0.38f, 0.48f, 0.74f, 0.80f };
  for (int i = 0; i < 5; i++)
    for (int k = 0; k < 3; k++)
      hand[i][k] = k0[k] + a[k] * along[i];
  sweep(p, hand, wide, flat, 5, 9, X, &GLOVE);
  // Thumb: from the heel of the hand, under the bar, against the fingertips.
  float tp[5][3] = { { -0.020f * thumb, hand[2][1] * 0.8f + hand[1][1] * 0.2f, hand[2][2] * 0.8f + hand[1][2] * 0.2f },
                     { -0.041f * thumb, hand[1][1] - 0.006f, hand[1][2] + 0.012f },
                     { -0.046f * thumb, -(r + 0.011f), -r * 0.35f },
                     { -0.036f * thumb, -(r + 0.012f), r * 0.6f },
                     { -0.024f * thumb, -(r + 0.009f), r + 0.010f } };
  static const float tr[5] = { 0.016f, 0.0155f, 0.0130f, 0.0118f, 0.0055f };
  sweep(p, tp, tr, NULL, 5, 6, X, &GLOVE);
  // Knitted cuff, then the padded sleeve.
  static const Mat CUFF = { T_GLOVE, 0.42f, 0.50f, 0.66f, 0.0f };
  float cuff[3][3], sleeve[4][3];
  static const float ca[3] = { 0.100f, 0.112f, 0.142f }, cr[3] = { 0.033f, 0.0355f, 0.036f }, sa[4] = { 0.130f, 0.140f, 0.22f, 0.46f },
                     sr[4] = { 0.036f, 0.0445f, 0.050f, 0.062f };
  for (int k = 0; k < 3; k++) {
    for (int i = 0; i < 3; i++)
      cuff[i][k] = k0[k] + a[k] * ca[i];
    for (int i = 0; i < 4; i++)
      sleeve[i][k] = k0[k] + a[k] * sa[i];
  }
  sweep(p, cuff, cr, NULL, 3, 9, X, &CUFF);
  sweep(p, sleeve, sr, NULL, 4, 9, X, &SLEEVE);
}

// ---------------------------------------------------------------------------
// Extinguisher OP-5. Origin: middle of the cylinder. The levers run back to -z,
// the hose leaves at +z, the label and the gauge look to -x.
// ---------------------------------------------------------------------------
static void extinguisher(const Pen *p, float pressure, float squeeze)
{
  static const float body[][2] = { { 0.0f, -0.205f }, { 0.056f, -0.205f }, { 0.066f, -0.198f }, { 0.070f, -0.185f }, { 0.070f, 0.105f },
                                   { 0.068f, 0.122f }, { 0.060f, 0.140f },  { 0.045f, 0.154f },  { 0.026f, 0.162f } };
  static const float foot[][2] = { { 0.066f, -0.212f }, { 0.0745f, -0.210f }, { 0.0745f, -0.176f }, { 0.070f, -0.172f } };
  static const float weld[][2] = { { 0.070f, 0.088f }, { 0.0725f, 0.092f }, { 0.070f, 0.096f } };
  static const float neck[][2] = { { 0.024f, 0.158f }, { 0.024f, 0.172f }, { 0.018f, 0.174f }, { 0.018f, 0.196f } };
  static const float nut[][2] = { { 0.021f, 0.172f }, { 0.027f, 0.174f }, { 0.027f, 0.186f }, { 0.021f, 0.188f } };
  static const float wrap[][2] = { { 0.0708f, -0.118f }, { 0.0708f, 0.062f } };
  static const float band[][2] = { { 0.0706f, 0.066f }, { 0.0706f, 0.078f } };
  static const Mat WHITEBAND = { T_WHITE, 0.84f, 0.82f, 0.76f, 0.3f };
  lathe(p, body, 9, 14, 0, 1, 4, &RED);
  lathe(p, foot, 4, 14, 0, 1, 4, &PLASTIC);
  lathe(p, weld, 3, 14, 0, 1, 4, &RED);
  Pen front = pen_at(p, 0, 0, 0, 1.5708f, 0, 0); // its -z is where the label looks
  lathe(&front, wrap, 2, 8, -0.20f, 0.20f, 1, &LABEL);
  lathe(p, band, 2, 14, 0, 1, 1, &WHITEBAND);
  lathe(p, neck, 4, 8, 0, 1, 1, &STEEL);
  lathe(p, nut, 4, 6, 0, 1, 1, &BRASS);
  // Valve block with a gauge looking at its owner.
  box(p, 0, 0.212f, 0.004f, 0.019f, 0.018f, 0.026f, &STEEL);
  Pen g = pen_at(&front, -0.002f, 0.213f, -0.026f, 0, 1.45f, 0); // y of this pen runs towards the viewer
  static const float dial[][2] = { { 0.022f, -0.008f }, { 0.0235f, 0.004f }, { 0.021f, 0.007f } };
  lathe(&g, dial, 3, 12, 0, 1, 1, &BRASS);
  const float r = 0.0205f;
  const float face[4][3] = { { -r, 0.0062f, -r }, { r, 0.0062f, -r }, { r, 0.0062f, r }, { -r, 0.0062f, r } };
  static const float up4[4][3] = { { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 }, { 0, 1, 0 } };
  static const float uv4[4][2] = { { 0.06f, 0.06f }, { 0.94f, 0.06f }, { 0.94f, 0.94f }, { 0.06f, 0.94f } };
  part(&g, face, up4, uv4, &GAUGE);
  float a = (-115.0f + 190.0f * clampf(pressure / 100.0f, 0, 1)) * 0.01745f;
  static const Mat NEEDLE = { T_BLACK, 1, 1, 1, 0 };
  bar(&g, V3(-sinf(a) * 0.004f, 0.0075f, -cosf(a) * 0.004f), V3(sinf(a) * 0.0155f, 0.0075f, cosf(a) * 0.0155f), V3(0, 1, 0), 0.001f,
      0.0032f, 0.001f, 0.0014f, &NEEDLE);
  // Carrying handle below, squeezed lever above, both running back.
  bar(p, V3(0, 0.222f, 0.022f), V3(0, 0.226f, -0.045f), V3(1, 0, 0), 0.024f, 0.012f, 0.026f, 0.010f, &STEEL);
  bar(p, V3(0, 0.226f, -0.045f), V3(0, 0.214f, -0.125f), V3(1, 0, 0), 0.026f, 0.010f, 0.022f, 0.009f, &STEEL);
  float open = lerpf(0.050f, 0.020f, squeeze);
  bar(p, V3(0, 0.236f, 0.026f), V3(0, 0.236f + open * 0.55f, -0.045f), V3(1, 0, 0), 0.022f, 0.010f, 0.026f, 0.010f, &RED);
  bar(p, V3(0, 0.236f + open * 0.55f, -0.045f), V3(0, 0.226f + open, -0.130f), V3(1, 0, 0), 0.026f, 0.010f, 0.020f, 0.009f, &RED);
  // Pin and its tag.
  bar(p, V3(-0.030f, 0.236f, 0.012f), V3(0.030f, 0.236f, 0.012f), V3(0, 1, 0), 0.004f, 0.004f, 0.004f, 0.004f, &STEEL);
  bar(p, V3(0.030f, 0.238f, 0.012f), V3(0.034f, 0.214f, 0.010f), V3(0, 0, 1), 0.014f, 0.002f, 0.014f, 0.002f, &BRASS);
}

// Horn of the hose: along +z of the pen, tip at z = 0.
static void horn(const Pen *p)
{
  Pen q = pen_at(p, 0, 0, 0, 0, -1.5708f, 0); // y of q = +z of p
  static const float outer[][2] = { { 0.0f, -0.200f }, { 0.013f, -0.200f }, { 0.0145f, -0.190f }, { 0.0145f, -0.120f }, { 0.018f, -0.112f },
                                    { 0.018f, -0.100f }, { 0.020f, -0.090f }, { 0.038f, 0.0f }, { 0.034f, 0.001f }, { 0.018f, -0.07f } };
  static const float ring[][2] = { { 0.0375f, -0.010f }, { 0.0405f, -0.008f }, { 0.0405f, 0.001f }, { 0.036f, 0.002f } };
  lathe(&q, outer, 10, 12, 0, 1, 2, &BLACK);
  lathe(&q, ring, 4, 12, 0, 1, 2, &STEEL);
}

static void hose(const Pen *p, const float a[3], const float ta[3], const float b[3], const float tb[3])
{
  enum { N = 13 };
  float pt[N][3], r[N];
  for (int i = 0; i < N; i++) {
    float t = (float)i / (N - 1), s = 1.0f - t;
    for (int k = 0; k < 3; k++)
      pt[i][k] = s * s * s * a[k] + 3 * s * s * t * (a[k] + ta[k]) + 3 * s * t * t * (b[k] - tb[k]) + t * t * t * b[k];
    r[i] = i == 0 || i == N - 1 ? 0.0125f : 0.0108f;
  }
  sweep(p, pt, r, NULL, N, 7, V3(0.3f, 0.2f, 0.93f), &BLACK);
}

// ---------------------------------------------------------------------------
// Crowbar along y: chisel at the bottom, gooseneck with a forked claw on top,
// the hook reaching towards +z. Origin: where the hand holds it.
// ---------------------------------------------------------------------------
static void crowbar(const Pen *p)
{
  enum { N = 17 };
  float pt[N][3], r[N], flat[N];
  static const float shaft[6] = { -0.235f, -0.215f, -0.170f, 0.02f, 0.20f, 0.335f };
  for (int i = 0; i < 6; i++) {
    pt[i][0] = 0;
    pt[i][1] = shaft[i];
    pt[i][2] = i < 2 ? -0.010f * (float)(2 - i) : 0.0f; // slightly cranked chisel
    r[i] = i == 0 ? 0.0165f : (i == 1 ? 0.0155f : 0.0128f);
    flat[i] = i == 0 ? 0.12f : (i == 1 ? 0.45f : 1.0f);
  }
  for (int i = 0; i < 9; i++) { // the bend: 165 degrees on a 4.6 cm radius
    float a = 2.88f * (float)(i + 1) / 9.0f, R = 0.046f;
    pt[6 + i][0] = 0;
    pt[6 + i][1] = 0.335f + R * sinf(a);
    pt[6 + i][2] = R - R * cosf(a);
    r[6 + i] = 0.0128f + 0.0006f * (float)(i > 5 ? i - 5 : 0);
    flat[6 + i] = i > 5 ? 1.0f - 0.16f * (float)(i - 5) : 1.0f;
  }
  for (int i = 0; i < 2; i++) { // neck of the claw
    float d = 0.016f * (float)(i + 1);
    pt[15 + i][0] = 0;
    pt[15 + i][1] = pt[14][1] - d * 0.97f;
    pt[15 + i][2] = pt[14][2] + d * 0.24f;
    r[15 + i] = 0.0165f + 0.003f * (float)i;
    flat[15 + i] = 0.36f - 0.1f * (float)i;
  }
  sweep(p, pt, r, flat, N, 6, V3(1, 0, 0), &TOOL);
  // Two tines with a V between them, ground bright.
  const float *e = pt[N - 1];
  for (int s = -1; s <= 1; s += 2)
    bar(p, V3(0.0085f * (float)s, e[1] + 0.003f, e[2]), V3(0.0135f * (float)s, e[1] - 0.040f, e[2] + 0.017f), V3(1, 0, 0), 0.020f, 0.0095f,
        0.0085f, 0.0025f, &STEEL);
  bar(p, V3(0, -0.215f, -0.018f), V3(0, -0.262f, -0.024f), V3(1, 0, 0), 0.031f, 0.012f, 0.034f, 0.002f, &STEEL);
  // Tape wound where it is held.
  static const float wound[][2] = { { 0.0135f, -0.078f }, { 0.0155f, -0.074f }, { 0.0148f, -0.02f }, { 0.0158f, 0.0f }, { 0.0148f, 0.03f },
                                    { 0.0155f, 0.072f }, { 0.0135f, 0.076f } };
  lathe(p, wound, 7, 8, 0, 1, 2, &TAPE);
}

// ---------------------------------------------------------------------------
// Supermarket trolley. Origin: middle of the handle; it rolls towards +z.
// ---------------------------------------------------------------------------
static void trolley(const Pen *p, float roll, bool hands)
{
  static const float X[3] = { 1, 0, 0 }, Y[3] = { 0, 1, 0 };
  // Basket corners: back/front, bottom/top, half width.
  static const float bz[2][2] = { { 0.13f, 0.09f }, { 0.70f, 0.80f } }, by[2][2] = { { -0.40f, -0.05f }, { -0.36f, -0.10f } },
                     bw[2][2] = { { 0.19f, 0.24f }, { 0.15f, 0.19f } };
  const float t = 0.0062f;
  for (int s = -1; s <= 1; s += 2) {
    for (int i = 0; i <= 8; i++) {
      float f = (float)i / 8.0f;
      bar(p, V3((float)s * lerpf(bw[0][0], bw[1][0], f), lerpf(by[0][0], by[1][0], f), lerpf(bz[0][0], bz[1][0], f)),
          V3((float)s * lerpf(bw[0][1], bw[1][1], f), lerpf(by[0][1], by[1][1], f), lerpf(bz[0][1], bz[1][1], f)), X, t, t, t, t, &WIRE);
    }
    for (int j = 0; j <= 4; j++) {
      float f = (float)j / 4.0f, th = j == 4 ? 0.013f : t;
      bar(p, V3((float)s * lerpf(bw[0][0], bw[0][1], f), lerpf(by[0][0], by[0][1], f), lerpf(bz[0][0], bz[0][1], f)),
          V3((float)s * lerpf(bw[1][0], bw[1][1], f), lerpf(by[1][0], by[1][1], f), lerpf(bz[1][0], bz[1][1], f)), Y, th, th, th, th, &WIRE);
    }
    // Frame down to the wheels.
    bar(p, V3(0.235f * (float)s, 0, 0), V3(0.225f * (float)s, -0.42f, 0.10f), X, 0.018f, 0.018f, 0.018f, 0.018f, &STEEL);
    bar(p, V3(0.225f * (float)s, -0.42f, 0.10f), V3(0.20f * (float)s, -0.80f, 0.02f), X, 0.018f, 0.018f, 0.018f, 0.018f, &STEEL);
    bar(p, V3(0.20f * (float)s, -0.80f, 0.02f), V3(0.17f * (float)s, -0.80f, 0.72f), Y, 0.018f, 0.018f, 0.018f, 0.018f, &STEEL);
    bar(p, V3(0.17f * (float)s, -0.80f, 0.70f), V3(0.16f * (float)s, -0.38f, 0.62f), X, 0.016f, 0.016f, 0.016f, 0.016f, &STEEL);
    for (int k = 0; k < 2; k++) {
      static const float tyre[][2] = { { 0.0f, -0.016f }, { 0.058f, -0.016f }, { 0.062f, 0.0f }, { 0.058f, 0.016f }, { 0.0f, 0.016f } };
      Pen w = pen_at(p, (k ? 0.17f : 0.20f) * (float)s, -0.895f, k ? 0.68f : 0.06f, 0, roll, 0);
      Pen w2 = pen_at(&w, 0, 0, 0, 0, 0, 1.5708f);
      if (!hands)
        lathe(&w2, tyre, 5, 10, 0, 1, 1, &RUBBER);
    }
  }
  for (int e = 0; e < 2; e++) // front and back grids
    for (int i = 0; i <= 5; i++) {
      float f = (float)i / 5.0f * 2.0f - 1.0f;
      bar(p, V3(f * bw[e][0], by[e][0], bz[e][0]), V3(f * bw[e][1], by[e][1], bz[e][1]), X, t, t, t, t, &WIRE);
      float g = (float)i / 5.0f, th = i == 5 ? 0.013f : t;
      bar(p, V3(-lerpf(bw[e][0], bw[e][1], g), lerpf(by[e][0], by[e][1], g), lerpf(bz[e][0], bz[e][1], g)),
          V3(lerpf(bw[e][0], bw[e][1], g), lerpf(by[e][0], by[e][1], g), lerpf(bz[e][0], bz[e][1], g)), Y, th, th, th, th, &WIRE);
    }
  for (int i = 0; i < 5; i++) { // floor of the basket
    float x = -0.13f + 0.065f * (float)i;
    bar(p, V3(x, by[0][0], bz[0][0]), V3(x * 0.85f, by[1][0], bz[1][0]), Y, t, t, t, t, &WIRE);
  }
  // The load that does the ramming: bricks.
  static const Mat SACK = { T_CARDBOARD, 0.95f, 0.95f, 0.95f, 0 };
  box(p, -0.05f, -0.315f, 0.52f, 0.09f, 0.055f, 0.11f, &BRICKS);
  box(p, 0.075f, -0.325f, 0.36f, 0.075f, 0.050f, 0.11f, &BRICKS);
  box(p, 0.02f, -0.225f, 0.46f, 0.085f, 0.040f, 0.10f, &BRICKS);
  box(p, -0.09f, -0.30f, 0.26f, 0.07f, 0.075f, 0.08f, &SACK);
  // Handle: a bar with a red sleeve and end caps, a plate of the chain on it.
  Pen h = pen_at(p, 0, 0, 0, 0, 0, 1.5708f);
  static const float rod[][2] = { { 0.0f, -0.262f }, { 0.016f, -0.262f }, { 0.016f, 0.262f }, { 0.0f, 0.262f } };
  static const float sleeve[][2] = { { 0.0165f, -0.21f }, { 0.0195f, -0.205f }, { 0.0195f, 0.205f }, { 0.0165f, 0.21f } };
  lathe(&h, rod, 4, 8, 0, 1, 1, &BLACK);
  lathe(&h, sleeve, 4, 10, 0, 1, 4, &GRIP);
  static const Mat PLATE = { T_WHITE, 0.95f, 0.95f, 0.9f, 0.3f }, PLATE2 = { T_RED, 1.3f, 0.8f, 0.8f, 0.3f };
  bar(p, V3(-0.055f, 0.006f, -0.018f), V3(0.055f, 0.006f, -0.018f), Y, 0.030f, 0.006f, 0.030f, 0.006f, &PLATE);
  bar(p, V3(-0.045f, 0.004f, -0.0215f), V3(0.045f, 0.004f, -0.0215f), Y, 0.010f, 0.002f, 0.010f, 0.002f, &PLATE2);
}

// ---------------------------------------------------------------------------
// In the hands
// ---------------------------------------------------------------------------
static float ease(float t) { return t * t * (3.0f - 2.0f * t); }

// Where the horn is held, in view space.
static void horn_pose(const HandState *h, float at[3], float *yaw, float *pitch)
{
  float shake = h->spraying ? 1.0f : 0.0f;
  at[0] = -0.105f + shake * 0.0035f * sinf(h->time * 71.0f) - h->sway_x * 0.5f;
  at[1] = -0.178f + shake * (0.012f + 0.003f * sinf(h->time * 53.0f)) - h->sway_y * 0.5f + 0.005f * sinf(h->bob * 2.0f);
  at[2] = 0.58f - shake * 0.012f;
  *yaw = 0.12f;
  *pitch = lerpf(0.14f, 0.02f, shake);
}

void items_nozzle(const View *v, const HandState *h, float pos[3], float dir[3])
{
  float at[3], yaw, pitch;
  horn_pose(h, at, &yaw, &pitch);
  float tip[3] = { at[0] + 0.12f * sinf(yaw), at[1] + 0.12f * sinf(pitch), at[2] + 0.12f };
  for (int k = 0; k < 3; k++) {
    pos[k] = v->eye[k] + v->right[k] * tip[0] + v->up[k] * tip[1] + v->fwd[k] * tip[2];
    dir[k] = v->fwd[k] + v->right[k] * 0.07f - v->up[k] * 0.09f; // crosses the picture to just under the sight
  }
  norm3(dir);
}

void items_view(Quads *q, const View *v, const HandState *h)
{
  if (h->item == ITEM_NONE)
    return;
  const float size = h->item == ITEM_CART ? 0.20f : 0.30f; // nearest part stays past the near plane, farthest within 0.3 m
  Pen p;
  memset(&p, 0, sizeof p);
  p.q = q;
  p.raw = true;
  float swing_y = sinf(h->bob * 2.0f) * 0.006f, swing_x = cosf(h->bob) * 0.007f;
  if (!h->grounded)
    swing_x = 0.0f, swing_y = 0.004f * sinf(h->time * 2.1f) - 0.006f;
  float drop = ease(clampf(h->raise, 0, 1)) * -0.42f;
  for (int k = 0; k < 3; k++) {
    p.o[k] = v->eye[k] + size * (v->right[k] * (swing_x - h->sway_x) + v->up[k] * (swing_y - h->sway_y + drop));
    p.x[k] = v->right[k] * size;
    p.y[k] = v->up[k] * size;
    p.z[k] = v->fwd[k] * size;
    p.light[k] = clampf(h->light[k] * 1.05f + (h->flash ? 0.22f : 0.0f), 0.30f, 1.35f);
    p.key[k] = v->up[k] * 0.80f - v->right[k] * 0.42f - v->fwd[k] * 0.42f;
    p.half_way[k] = p.key[k] - v->fwd[k];
  }
  norm3(p.key);
  norm3(p.half_way);
  memcpy(p.viewer, v->eye, sizeof p.viewer);
  find_viewer(&p);

  if (h->item == ITEM_EXTINGUISHER) {
    // Held by the levers with the right hand, label to the viewer; the left
    // hand aims the horn.
    float fire = h->spraying ? 1.0f : 0.0f, press = h->spraying ? 1.0f : clampf(h->use * 1.5f, 0, 1);
    float jit = fire * 0.0022f * sinf(h->time * 61.0f);
    Pen b = pen_at(&p, 0.225f + jit, -0.205f - fire * 0.006f, 0.60f, -1.30f, 0, 0);
    b = pen_at(&b, 0, 0, 0, 0, 0.13f, 0.16f + 0.03f * fire); // leans: top to the left and away
    extinguisher(&b, h->pressure, press);
    Pen grip = pen_at(&b, 0, 0.234f, -0.082f, 1.5708f, 0, 0); // x of the hand runs out along the levers
    fist(&p, &grip, 0.0145f, 1.0f, V3(0.60f, -0.36f, -0.71f));
    float at[3], yaw, pitch;
    horn_pose(h, at, &yaw, &pitch);
    Pen n = pen_at(&p, at[0], at[1], at[2] + 0.12f, yaw, pitch, 0);
    horn(&n);
    Pen lh = pen_at(&n, 0, 0, -0.155f, -1.5708f, 0, 0);
    fist(&p, &lh, 0.0150f, -1.0f, V3(-0.62f, -0.55f, -0.56f));
    float from[3], out[3], to[3], in[3];
    float w0[3], w1[3], d0[3], d1[3];
    to_world(&b, 0.0f, 0.205f, 0.030f, w0);
    to_world(&n, 0, 0, -0.196f, w1);
    for (int k = 0; k < 3; k++) {
      d0[k] = b.z[k] * 0.13f - p.y[k] * 0.16f; // hangs in a loop below the picture, out of the jet's way
      d1[k] = n.z[k] * 0.14f + p.y[k] * 0.22f;
      w0[k] -= p.o[k];
      w1[k] -= p.o[k];
    }
    const float inv = 1.0f / (size * size); // world -> pen space
#define LOCAL(dst, src) dst[0] = dot3(src, p.x) * inv, dst[1] = dot3(src, p.y) * inv, dst[2] = dot3(src, p.z) * inv
    LOCAL(from, w0);
    LOCAL(to, w1);
    LOCAL(out, d0);
    LOCAL(in, d1);
#undef LOCAL
    hose(&p, from, out, to, in);
  } else if (h->item == ITEM_CROWBAR) {
    // use runs 1 -> 0: draw back, strike, stay a moment, return.
    float t = 1.0f - clampf(h->use, 0, 1), back = 0.0f, hit = 0.0f;
    if (h->use > 0.0f) {
      back = t < 0.05f ? ease(t / 0.05f) : (t < 0.14f ? 1.0f - ease((t - 0.05f) / 0.09f) : 0.0f); // quick: the blow lands at once
      hit = t < 0.05f ? 0.0f : (t < 0.14f ? ease((t - 0.05f) / 0.09f) : 1.0f - ease(clampf((t - 0.34f) / 0.66f, 0, 1)));
    }
    float jar = h->strike > 0.0f ? h->strike * 0.010f * sinf(h->time * 90.0f) : 0.0f;
    Pen b = pen_at(&p, 0.245f - 0.16f * hit + 0.03f * back + jar, -0.165f + 0.05f * hit + 0.05f * back, 0.52f + 0.10f * hit - 0.04f * back,
                   -0.30f - 0.35f * hit, 0.28f * back - 0.20f - 1.05f * hit, -0.34f - 0.25f * hit + 0.10f * back);
    crowbar(&b);
    Pen grip = pen_at(&b, 0, 0, 0, 0, 0, 1.5708f); // x of the fist runs along the bar
    fist(&p, &grip, 0.0155f, 1.0f, V3(0.42f, -0.52f, -0.74f));
  } else {
    float run = h->use > 0.3f ? 1.0f : 0.0f, rattle = clampf(h->speed / 11.0f, 0, 1) * 0.006f;
    Pen b = pen_at(&p, rattle * sinf(h->time * 47.0f), -0.215f + rattle * sinf(h->time * 61.0f), 0.62f + 0.05f * run, 0,
                   0.10f - 0.04f * run, rattle * 1.5f * sinf(h->time * 39.0f));
    trolley(&b, h->bob * 3.0f, true);
    for (int s = -1; s <= 1; s += 2) {
      Pen grip = pen_at(&b, 0.155f * (float)s, 0, 0, 0, 0, 0);
      fist(&p, &grip, 0.019f, (float)s, V3(0.30f * (float)s, -0.50f, -0.81f));
    }
  }
}

// ---------------------------------------------------------------------------
// Lying in the world, slowly turning
// ---------------------------------------------------------------------------
void items_pickup(Quads *q, int item, const float pos[3], float yaw, const float light[3], const float eye[3])
{
  Pen p;
  memset(&p, 0, sizeof p);
  p.q = q;
  const float size = item == ITEM_CART ? 0.95f : 1.45f; // small things are shown larger, to be found
  memcpy(p.o, pos, sizeof p.o);
  p.x[0] = size * cosf(yaw);
  p.x[2] = size * sinf(yaw);
  p.y[1] = size;
  p.z[0] = -size * sinf(yaw);
  p.z[2] = size * cosf(yaw);
  for (int k = 0; k < 3; k++)
    p.light[k] = clampf(light[k] * 1.15f, 0.45f, 1.4f);
  p.key[0] = 0.4f, p.key[1] = 0.8f, p.key[2] = 0.4f;
  norm3(p.key);
  memcpy(p.half_way, p.key, sizeof p.key);
  memcpy(p.viewer, eye, sizeof p.viewer);
  find_viewer(&p);
  bool near = hypotf(eye[0] - pos[0], eye[2] - pos[2]) < 14.0f; // farther off, small parts are lost anyway
  if (item == ITEM_EXTINGUISHER) {
    extinguisher(&p, 100, 0);
    if (!near)
      return;
    Pen n = pen_at(&p, 0.092f, -0.02f, 0.012f, 0, -1.40f, 0);
    horn(&n);
    hose(&p, V3(0, 0.205f, 0.03f), V3(0.03f, 0.02f, 0.14f), V3(0.092f, 0.172f, 0.045f), V3(0.0f, -0.12f, -0.02f));
  } else if (item == ITEM_CROWBAR) {
    Pen b = pen_at(&p, 0, -0.03f, 0, 0, 0, 0.5f);
    crowbar(&b);
  } else {
    Pen b = pen_at(&p, 0, 0.02f, -0.35f, 0, 0, 0);
    trolley(&b, 0, false);
  }
}
