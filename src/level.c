/* PMAP 1: bounded, line-oriented UTF-8 text, parsed identically on x86 and PPC.
 * Never serialise C memory layouts. Numeric syntax and output are locale-free. */
#include "level.h"
#include "poly.h"
#include "lighting.h"
#include <inttypes.h>
#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool fail(LevelError *e, unsigned line, const char *fmt, ...)
{
  if (e) {
    e->line = line;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e->message, sizeof e->message, fmt, ap);
    va_end(ap);
  }
  return false;
}

void level_error_text(const LevelError *e, char *out, unsigned capacity)
{
  if (!capacity) return;
  if (e && e->line) snprintf(out, capacity, "line %u: %s", e->line, e->message);
  else snprintf(out, capacity, "%s", e ? e->message : "unknown map error");
}

void level_init(Level *l)
{
  memset(l, 0, sizeof *l);
  strcpy(l->name, "Untitled");
  strcpy(l->objective, "EXPLORE THE LEVEL");
  l->fog_density = 0.036f;
  l->kill_y = -10.0f;
  l->next_id = 1;
  l->ambient_color[0] = 0.68f; l->ambient_color[1] = 0.76f; l->ambient_color[2] = 1.0f;
  l->ambient_intensity = 0.24f; l->lightmap_scale = 0.5f;
}

void level_free(Level *l)
{
  free(l->brushes);
  free(l->entities);
  free(l->surfaces);
  free(l->displacements);
  free(l->convex);
  lighting_bake_release(l->bake);
  level_init(l);
}

static void *grow(void *p, int count, int *capacity, int max, size_t size)
{
  if (count >= max) return NULL;
  if (count < *capacity) return p;
  int cap = *capacity ? *capacity * 2 : 32;
  if (cap > max) cap = max;
  void *n = realloc(p, (size_t)cap * size);
  if (n) *capacity = cap;
  return n;
}

uint32_t level_new_id(Level *l)
{
  if (!l->next_id || l->next_id >= 0x7fffffffu) return 0;
  return l->next_id++;
}

LevelBrush *level_add_brush(Level *l)
{
  if(!l->next_id || l->next_id >= 0x7fffffffu) return NULL;
  LevelBrush *p = grow(l->brushes, l->brush_count, &l->brush_capacity,
                       LEVEL_MAX_BRUSHES, sizeof *p);
  if (!p) return NULL;
  l->brushes = p;
  LevelBrush *b = &p[l->brush_count++];
  memset(b, 0, sizeof *b);
  b->id = level_new_id(l);
  strcpy(b->name, "Brush");
  b->solid = b->fine = 1;
  b->seed = (uint8_t)b->id;
  b->tint[0] = b->tint[1] = b->tint[2] = 1.0f;
  for (int k = 0; k < 3; k++) b->max[k] = 1.0f;
  return b;
}

const char *level_entity_name(int type)
{
  static const char *const names[] = {
    "spawn", "checkpoint", "pickup", "light", "waypoint", "observer", "goal", "sun"
  };
  return type >= 0 && type < LE_TYPE_COUNT ? names[type] : "unknown";
}

LevelEntity *level_add_entity(Level *l, int type)
{
  if (type < 0 || type >= LE_TYPE_COUNT || !l->next_id || l->next_id >= 0x7fffffffu) return NULL;
  LevelEntity *p = grow(l->entities, l->entity_count, &l->entity_capacity,
                        LEVEL_MAX_ENTITIES, sizeof *p);
  if (!p) return NULL;
  l->entities = p;
  LevelEntity *e = &p[l->entity_count++];
  memset(e, 0, sizeof *e);
  e->id = level_new_id(l); e->type = type;
  snprintf(e->name, sizeof e->name, "%s", level_entity_name(type));
  e->color[0] = 1.0f; e->color[1] = 0.82f; e->color[2] = 0.6f;
  e->radius = 8.0f; e->item = 1; e->mode = LEVEL_WIN_GOAL;
  strcpy(e->text, "FOLLOW THE MARKER");
  if (type == LE_SUN) {
    e->direction[0] = -0.4f; e->direction[1] = -0.89442719f; e->direction[2] = -0.2f;
    e->color[0] = 1; e->color[1] = 0.93f; e->color[2] = 0.78f; e->intensity = 1;
  }
  return e;
}

LevelSurface *level_add_surface(Level *l)
{
  LevelSurface *p = grow(l->surfaces, l->surface_count, &l->surface_capacity,
                         LEVEL_MAX_SURFACES, sizeof *p);
  if (!p) return NULL;
  l->surfaces = p;
  LevelSurface *s = &p[l->surface_count++];
  memset(s, 0, sizeof *s); s->direction = 6;
  return s;
}

LevelDisplacement *level_displacement(Level *l, uint32_t id)
{
  for (int i=0;i<l->displacement_count;i++) if(l->displacements[i].brush_id==id) return &l->displacements[i];
  return NULL;
}
const LevelDisplacement *level_displacement_const(const Level *l, uint32_t id)
{
  for (int i=0;i<l->displacement_count;i++) if(l->displacements[i].brush_id==id) return &l->displacements[i];
  return NULL;
}
LevelDisplacement *level_add_displacement(Level *l, uint32_t id, int power)
{
  if(power<2 || power>LEVEL_DISP_MAX_POWER || level_displacement(l,id)) return NULL;
  LevelDisplacement *p=grow(l->displacements,l->displacement_count,&l->displacement_capacity,LEVEL_MAX_DISPLACEMENTS,sizeof *p);
  if(!p) return NULL;
  l->displacements=p;
  LevelDisplacement *d=&p[l->displacement_count++];memset(d,0,sizeof *d);
  d->brush_id=id;d->power=(uint8_t)power;
  int n=(1<<power)+1;d->rows=(1u<<n)-1u;
  for(int z=0;z<n;z++)for(int x=0;x<n;x++)d->height[z*LEVEL_DISP_STRIDE+x]=1;
  return d;
}
LevelConvex *level_convex(Level *l, uint32_t id) {
  for (int i = 0; i < l->convex_count; i++)
    if (l->convex[i].brush_id == id)
      return &l->convex[i];
  return NULL;
}
const LevelConvex *level_convex_const(const Level *l, uint32_t id) {
  for (int i = 0; i < l->convex_count; i++)
    if (l->convex[i].brush_id == id)
      return &l->convex[i];
  return NULL;
}
LevelConvex *level_add_convex(Level *l, uint32_t id) {
  if (level_convex(l, id))
    return NULL;
  LevelConvex *p = grow(l->convex, l->convex_count, &l->convex_capacity, LEVEL_MAX_CONVEX, sizeof *p);
  if (!p)
    return NULL;
  l->convex = p;
  p = &p[l->convex_count++];
  memset(p, 0, sizeof *p);
  p->brush_id = id;
  return p;
}
LevelUV *level_face_uv(Level *l, uint32_t id, int face) {
  for (int i = 0; i < l->brush_count; i++)
    if (l->brushes[i].id == id) {
      LevelBrush *b = &l->brushes[i];
      LevelConvex *p = level_convex(l, id);
      if (b->shape == LS_CONVEX)
        return p && face >= 0 && face < p->face_count ? &p->face[face].uv : NULL;
      return face >= 0 && face < 6 ? &b->uv[face] : NULL;
    }
  return NULL;
}
bool level_uv_valid(const LevelUV *u) {
  if (u->enabled > 1)
    return false;
  if (!u->enabled)
    return true;
  for (int k = 0; k < 2; k++)
    if (!isfinite(u->scale[k]) || fabsf(u->scale[k]) < 0.03125f || fabsf(u->scale[k]) > 1024 ||
        !isfinite(u->offset[k]) || fabsf(u->offset[k]) > 100000)
      return false;
  return isfinite(u->rotation) && fabsf(u->rotation) <= 36000;
}
const LevelTexture *level_texture(const Level *l, int material)
{
  for(int i=0;i<l->texture_count;i++)if(l->textures[i].material==material)return &l->textures[i];
  return NULL;
}
bool level_asset_path_valid(const char *p)
{
  size_t n=strlen(p);if(!n || n>=LEVEL_ASSET_PATH || p[0]=='/')return false;
  const char *component=p;
  for(const char *s=p;;s++) {
    unsigned char c=(unsigned char)*s;
    if(c && (c<32 || c==':' || c=='\\' || c=='"' || c=='*' || c=='?' || c=='<' || c=='>' || c=='|')) return false;
    if(!c || c=='/') {
      size_t len=(size_t)(s-component);
      if(!len || (len==1 && component[0]=='.') || (len==2 && component[0]=='.' && component[1]=='.') || component[len-1]=='.' || component[len-1]==' ')return false;
      component=s+1;
    }
    if(!c)break;
  }
  return true;
}
bool level_asset_resolve(const char *map,const char *relative,char *out,unsigned cap)
{
  if(!cap || !level_asset_path_valid(relative))return false;
  const char *last=NULL;for(const char *s=map;*s;s++)if(*s=='/' || *s=='\\')last=s;
  size_t n=last?(size_t)(last-map)+1:0,r=strlen(relative);
  if(n+r>=cap)return false;
  memcpy(out,map,n);memcpy(out+n,relative,r+1);return true;
}

bool level_clone(Level *dst, const Level *src, bool surfaces)
{
  Level n = *src;
  n.bake = lighting_bake_retain(src->bake);
  n.brushes = NULL;
  n.entities = NULL;
  n.surfaces = NULL;
  n.displacements = NULL;
  n.convex = NULL;
  n.convex_capacity = n.convex_count;
  n.displacement_capacity = n.displacement_count;
  n.brush_capacity = n.brush_count;
  n.entity_capacity = n.entity_count;
  n.surface_capacity = n.surface_count = surfaces ? src->surface_count : 0;
  if (n.brush_count) {
    n.brushes = malloc((size_t)n.brush_count * sizeof *n.brushes);
    if (!n.brushes) goto oom;
    memcpy(n.brushes, src->brushes, (size_t)n.brush_count * sizeof *n.brushes);
  }
  if (n.entity_count) {
    n.entities = malloc((size_t)n.entity_count * sizeof *n.entities);
    if (!n.entities) goto oom;
    memcpy(n.entities, src->entities, (size_t)n.entity_count * sizeof *n.entities);
  }
  if (n.surface_count) {
    n.surfaces = malloc((size_t)n.surface_count * sizeof *n.surfaces);
    if (!n.surfaces) goto oom;
    memcpy(n.surfaces, src->surfaces, (size_t)n.surface_count * sizeof *n.surfaces);
  }
  if(n.displacement_count) {
    n.displacements=malloc((size_t)n.displacement_count*sizeof *n.displacements);
    if(!n.displacements)goto oom;
    memcpy(n.displacements,src->displacements,(size_t)n.displacement_count*sizeof *n.displacements);
  }
  if (n.convex_count) {
    n.convex = malloc((size_t)n.convex_count * sizeof *n.convex);
    if (!n.convex)
      goto oom;
    memcpy(n.convex, src->convex, (size_t)n.convex_count * sizeof *n.convex);
  }
  level_free(dst); *dst = n;
  return true;
oom:
  level_free(&n);
  return false;
}

bool level_material_valid(int t)
{
  return (t >= 0 && t <= 127) || (t >= 200 && t <= 203) || (t >= 300 && t <= 303) || (t >= LEVEL_TEXTURE_FIRST && t < LEVEL_TEXTURE_FIRST+LEVEL_MAX_TEXTURES);
}

bool level_parse_float(const char *s, float *out)
{
  /* Explicit decimal parsing: no locale, hex, NaN, Inf or signed-char ctype. */
  int sign = 1, exp = 0, esign = 1, digits = 0;
  double value = 0.0, scale = 0.1;
  if (*s == '-' || *s == '+') { if (*s == '-') sign = -1; s++; }
  while (*s >= '0' && *s <= '9') {
    value = value * 10.0 + (*s++ - '0'); digits++;
    if (!isfinite(value)) return false;
  }
  if (*s == '.') {
    s++;
    while (*s >= '0' && *s <= '9') {
      value += (*s++ - '0') * scale; scale *= 0.1; digits++;
    }
  }
  if (!digits) return false;
  if (*s == 'e' || *s == 'E') {
    s++;
    if (*s == '-' || *s == '+') { if (*s == '-') esign = -1; s++; }
    if (*s < '0' || *s > '9') return false;
    while (*s >= '0' && *s <= '9') {
      exp = exp * 10 + (*s++ - '0');
      if (exp > 400) return false;
    }
  }
  if (*s) return false;
  value *= (double)sign * pow(10.0, (double)(exp * esign));
  float f = (float)value;
  if (!isfinite(value) || !isfinite(f)) return false;
  *out = f;
  return true;
}

static bool finite_range(float v, float lo, float hi) { return isfinite(v) && v >= lo && v <= hi; }
static bool position(const float p[3])
{
  return finite_range(p[0], -LEVEL_MAX_COORD, LEVEL_MAX_COORD) &&
         finite_range(p[1], -LEVEL_MAX_COORD, LEVEL_MAX_COORD) &&
         finite_range(p[2], -LEVEL_MAX_COORD, LEVEL_MAX_COORD);
}
static int compare_id(const void *a, const void *b)
{
  uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
  return (x > y) - (x < y);
}

static bool valid_text(const char *text, size_t cap)
{
  size_t n=0;while(n<cap && text[n]) n++;
  if(n==cap) return false;
  const unsigned char *s=(const unsigned char *)text;
  for(size_t i=0;i<n;) {
    unsigned char c=s[i++];
    if(c<0x80) {if(c<32 && c!='\n' && c!='\r' && c!='\t')return false;continue;}
    int length=c>=0xc2 && c<=0xdf?2:c>=0xe0 && c<=0xef?3:c>=0xf0 && c<=0xf4?4:0;
    if(!length || i+(size_t)length-1>n) return false;
    uint32_t cp=c & (length==2?31u:length==3?15u:7u);
    for(int k=1;k<length;k++) {
      unsigned char d=s[i++];if((d&0xc0)!=0x80)return false;
      cp=(cp<<6)|(d&63u);
    }
    if(cp<(length==2?0x80u:length==3?0x800u:0x10000u) || cp>0x10ffffu || (cp>=0xd800u && cp<=0xdfffu))return false;
  }
  return true;
}

bool level_validate(const Level *l, LevelError *e)
{
  if (e) memset(e, 0, sizeof *e);
  if (l->brush_count < 0 || l->brush_count > LEVEL_MAX_BRUSHES || l->entity_count < 0 ||
      l->entity_count > LEVEL_MAX_ENTITIES || l->surface_count < 0 || l->surface_count > LEVEL_MAX_SURFACES ||
      (l->convex_count < 0 || l->convex_count > LEVEL_MAX_CONVEX || (l->convex_count && !l->convex)) ||
      (l->brush_count && !l->brushes) || (l->entity_count && !l->entities) ||
      (l->surface_count && !l->surfaces) || l->displacement_count < 0 ||
      l->displacement_count > LEVEL_MAX_DISPLACEMENTS || (l->displacement_count && !l->displacements) ||
      l->texture_count < 0 || l->texture_count > LEVEL_MAX_TEXTURES)
    return fail(e, 0, "invalid object counts or storage");
  for (int k = 0; k < 3; k++)
    if (!finite_range(l->ambient_color[k], 0, 1)) return fail(e, 0, "Ambient RGB must be 0..1");
  if (!finite_range(l->ambient_intensity, 0, 4) || !finite_range(l->lightmap_scale, .125f, 4))
    return fail(e, 0, "Ambient intensity 0..4; lightmap scale 0.125..4 metres/luxel");
  if (!lighting_bake_valid(l->bake)) return fail(e, 0, "invalid/truncated baked lighting payload");
  if (!valid_text(l->name, sizeof l->name) || !valid_text(l->objective, sizeof l->objective))
    return fail(e, 0, "map name/objective must be bounded valid UTF-8");
  if (!finite_range(l->fog_density, 0.005f, 0.5f) ||
      !finite_range(l->kill_y, -LEVEL_MAX_COORD, LEVEL_MAX_COORD))
    return fail(e, 0, "environment out of range (fog 0.005..0.5)");
  if(!valid_text(l->sky,sizeof l->sky) || (l->sky[0] && !level_asset_path_valid(l->sky)) ||
     !finite_range(l->sky_yaw,-10000,10000))return fail(e,0,"invalid sky path or yaw");
  for(int i=0;i<l->texture_count;i++) {
    const LevelTexture *t=&l->textures[i];
    if(t->material<LEVEL_TEXTURE_FIRST || t->material>=LEVEL_TEXTURE_FIRST+LEVEL_MAX_TEXTURES ||
       !valid_text(t->name,sizeof t->name) || !valid_text(t->path,sizeof t->path) || !level_asset_path_valid(t->path))
      return fail(e,0,"invalid custom texture %d",i);
    for(int j=0;j<i;j++)if(t->material==l->textures[j].material)return fail(e,0,"duplicate custom material %u",t->material);
  }
  uint32_t ids[LEVEL_MAX_BRUSHES + LEVEL_MAX_ENTITIES];
  int nids = 0, counts[LE_TYPE_COUNT] = { 0 }, train_solids = 0;
  uint64_t grid_slots = 0, candidates = 0;
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    ids[nids++] = b->id;
    if (!valid_text(b->name, sizeof b->name) || !position(b->min) || !position(b->max))
      return fail(e, 0, "brush %u: invalid name or coordinates", b->id);
    for (int k = 0; k < 3; k++)
      if (b->min[k] >= b->max[k] || !finite_range(b->tint[k], 0, 16))
        return fail(e, 0, "brush %u: bounds must have positive size; tint 0..16", b->id);
    for (int f = 0; f < 6; f++)
      if (!level_material_valid(b->tex[f])) return fail(e, 0, "brush %u: unknown material %u", b->id, b->tex[f]);
    for(int f=0;f<6;f++)if(b->tex[f]>=LEVEL_TEXTURE_FIRST && !level_texture(l,b->tex[f]))
      return fail(e,0,"brush %u: custom material %u has no texture asset",b->id,b->tex[f]);
    if(b->shape>=LS_SHAPE_COUNT || (b->shape!=LS_BOX && b->kind!=LB_SOLID))
      return fail(e,0,"brush %u: invalid shape (ramps/displacements must be world brushes)",b->id);
    if((b->shape==LS_DISPLACEMENT) != (level_displacement_const(l,b->id)!=NULL))
      return fail(e,0,"brush %u: displacement grid/shape mismatch",b->id);
    if ((b->shape == LS_CONVEX) != (level_convex_const(l, b->id) != NULL))
      return fail(e, 0, "brush %u: convex ownership mismatch", b->id);
    for (int f = 0; f < 6; f++)
      if (!level_uv_valid(&b->uv[f]))
        return fail(e, 0, "brush %u: invalid UV mapping", b->id);
    if (b->editor_flags > 3)
      return fail(e, 0, "invalid editor flags");
    if (b->kind > LB_TRAIN || b->solid > 1 || b->hidden > 1 || b->fine < 1 || b->fine > 4)
      return fail(e, 0, "brush %u: invalid flags or subdivisions (1..4)", b->id);
    if(!b->hidden) for(int face=0;face<6;face++) {
      if(b->skip & (1u<<face)) continue;
      int axis=face/2, u=(axis+1)%3, v=(axis+2)%3;
      bool sign=b->tex[face]>=200 && b->tex[face]<300;
      float su=b->max[u]-b->min[u], sv=b->max[v]-b->min[v];
      uint64_t nu=sign||su<2.4f?1u:(uint64_t)(su/3.0f+0.5f)+1u;
      uint64_t nv=sign||sv<2.4f?1u:(uint64_t)(sv/3.0f+0.5f)+1u;
      candidates+=nu*nv*b->fine*b->fine;
      if(candidates>1048576u) return fail(e,0,"tessellation work budget exceeded (reduce brush sizes or subdivisions)");
    }
    if (b->kind == LB_TRAIN && b->solid) train_solids++;
    if (b->solid && b->kind != LB_TRAIN) {
      int x0 = (int)fmaxf(0, fminf(67, (b->min[0] + 104) / 4));
      int x1 = (int)fmaxf(0, fminf(67, (b->max[0] + 104) / 4));
      int z0 = (int)fmaxf(0, fminf(77, (b->min[2] + 224) / 4));
      int z1 = (int)fmaxf(0, fminf(77, (b->max[2] + 224) / 4));
      grid_slots += (uint64_t)(x1 - x0 + 1) * (uint64_t)(z1 - z0 + 1);
    }
  }
  for(int i=0;i<l->displacement_count;i++) {
    const LevelDisplacement *d=&l->displacements[i];
    if(d->power<2 || d->power>LEVEL_DISP_MAX_POWER)return fail(e,0,"displacement power must be 2..4");
    int n=(1<<d->power)+1;
    if(d->rows != (1u<<n)-1u)return fail(e,0,"displacement %u: missing height rows",d->brush_id);
    bool found=false;
    for(int j=0;j<l->brush_count;j++)if(l->brushes[j].id==d->brush_id && l->brushes[j].shape==LS_DISPLACEMENT)found=true;
    if(!found)return fail(e,0,"orphan displacement %u",d->brush_id);
    for(int j=0;j<i;j++)if(l->displacements[j].brush_id==d->brush_id)return fail(e,0,"duplicate displacement grid");
    for(int z=0;z<n;z++)for(int x=0;x<n;x++)if(!finite_range(d->height[z*LEVEL_DISP_STRIDE+x],0.000001f,1.0f))
      return fail(e,0,"displacement %u: normalised height must be >0 and <=1",d->brush_id);
  }
  for (int i = 0; i < l->convex_count; i++) {
    const LevelConvex *p = &l->convex[i];
    const LevelBrush *b = NULL;
    for (int j = 0; j < l->brush_count; j++)
      if (l->brushes[j].id == p->brush_id && l->brushes[j].shape == LS_CONVEX)
        b = &l->brushes[j];
    if (!b || !poly_validate(p))
      return fail(e, 0, "convex %u: invalid, open, concave or over-budget solid", p->brush_id);
    for (int j = 0; j < i; j++)
      if (l->convex[j].brush_id == p->brush_id)
        return fail(e, 0, "duplicate convex solid");
    float lo[3], hi[3];
    poly_bounds(p, lo, hi);
    for (int k = 0; k < 3; k++)
      if (fabsf(lo[k] - b->min[k]) > 0.002f || fabsf(hi[k] - b->max[k]) > 0.002f)
        return fail(e, 0, "convex %u: stale bounds", p->brush_id);
    for (int f = 0; f < p->face_count; f++)
      if (p->face[f].material >= LEVEL_TEXTURE_FIRST && !level_texture(l, p->face[f].material))
        return fail(e, 0, "convex material has no asset");
  }
  if (grid_slots > 120000) return fail(e, 0, "collision grid budget exceeded (%llu > 120000)", (unsigned long long)grid_slots);
  if (train_solids > 64) return fail(e, 0, "at most 64 solid train brushes are supported");
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *o = &l->entities[i];
    ids[nids++] = o->id;
    if (o->editor_flags > 3 || o->type < 0 || o->type >= LE_TYPE_COUNT || !position(o->pos) ||
        !finite_range(o->yaw, -10000, 10000) || !valid_text(o->name, sizeof o->name) ||
        !valid_text(o->text, sizeof o->text))
      return fail(e, 0, "entity %u: invalid type, text or coordinates", o->id);
    counts[o->type]++;
    if (o->type == LE_PICKUP && (o->item < 1 || o->item > 3))
      return fail(e, 0, "pickup %u: item must be 1, 2 or 3", o->id);
    if (o->type == LE_LIGHT) {
      for (int k = 0; k < 3; k++)
        if (!finite_range(o->color[k], 0, 16)) return fail(e, 0, "light %u: color out of range", o->id);
      if (!finite_range(o->radius, 0.1f, 128) || !finite_range(o->shaft_y, -LEVEL_MAX_COORD, LEVEL_MAX_COORD) ||
          o->shaft < 0 || o->shaft > 1 || o->flicker < 0 || o->flicker > 1)
        return fail(e, 0, "light %u: radius 0.1..128, shaft/flicker 0 or 1", o->id);
    }
    if (o->type == LE_SUN) {
      float length = 0;
      for (int k = 0; k < 3; k++) {
        if (!finite_range(o->color[k], 0, 1) || !finite_range(o->direction[k], -1, 1))
          return fail(e, 0, "Sun %u: RGB 0..1, finite unit direction", o->id);
        length += o->direction[k] * o->direction[k];
      }
      if (fabsf(length - 1) > .001f || !finite_range(o->intensity, 0, 4))
        return fail(e, 0, "Sun %u: unit direction, intensity 0..4", o->id);
    }
    if (o->type == LE_GOAL && (o->mode < LEVEL_WIN_GOAL || o->mode > LEVEL_WIN_TRAIN))
      return fail(e, 0, "goal %u: mode must be 1 (finish) or 2 (train)", o->id);
  }
  if (counts[LE_SPAWN] != 1) return fail(e, 0, "map needs exactly one player spawn");
  if (counts[LE_CHECKPOINT] + 1 > LEVEL_MAX_CHECKPOINTS || counts[LE_PICKUP] > LEVEL_MAX_PICKUPS ||
      counts[LE_LIGHT] > LEVEL_MAX_LIGHTS || counts[LE_WAYPOINT] > LEVEL_MAX_WAYPOINTS ||
      counts[LE_OBSERVER] > LEVEL_MAX_OBSERVERS || counts[LE_GOAL] > 1 || counts[LE_SUN] > 1)
    return fail(e, 0, "entity budget exceeded (checkpoints 12 incl. spawn, pickups 8, lights 128, waypoints 64, observers 8, goal 1, Sun 1)");
  int last_leg = -1;
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *o = &l->entities[i];
    if (o->type == LE_WAYPOINT) {
      if (o->leg < 0 || o->leg > counts[LE_CHECKPOINT] || o->leg < last_leg)
        return fail(e, 0, "waypoint %u: legs must be valid, nondecreasing checkpoint indices", o->id);
      last_leg = o->leg;
    }
  }
  qsort(ids, (size_t)nids, sizeof ids[0], compare_id);
  for (int i = 0; i < nids; i++)
    if (!ids[i] || ids[i] >= 0x7fffffffu || (i && ids[i] == ids[i - 1]))
      return fail(e, 0, "object IDs must be unique positive 31-bit integers");
  for (int i = 0; i < l->surface_count; i++) {
    const LevelSurface *s = &l->surfaces[i];
    if (s->direction != 6 && s->direction != 7) return fail(e, 0, "detail %d: direction must be 6 or 7", i);
    for (int j = 0; j < 4; j++) {
      const LevelVertex *v = &s->v[j];
      if (!position(v->pos)) return fail(e, 0, "detail %d: invalid position", i);
      for (int k = 0; k < 4; k++)
        if (!finite_range(v->color[k], 0, k == 3 ? 1 : 16)) return fail(e, 0, "detail %d: invalid color", i);
      for (int k = 0; k < 3; k++)
        if (!finite_range(v->normal[k], -8, 8)) return fail(e, 0, "detail %d: invalid normal", i);
      for (int k = 0; k < 2; k++)
        if (!finite_range(v->uv[k], 0, 1)) return fail(e, 0, "detail %d: UV must be inside atlas", i);
    }
  }
  return true;
}

#define LINE_SIZE 4096
#define TOKEN_MAX 128
#define TOKEN_SIZE 256
static bool whitespace(int c) { return c == ' ' || c == '\t' || c == '\r'; }

static int tokens(const char *p, char t[TOKEN_MAX][TOKEN_SIZE])
{
  int count = 0;
  while (*p) {
    while (whitespace((unsigned char)*p)) p++;
    if (!*p || *p == '#') break;
    if (count == TOKEN_MAX) return -1;
    int n = 0;
    bool quote = *p == '"';
    if (quote) p++;
    while (*p && (quote ? *p != '"' : !whitespace((unsigned char)*p) && *p != '#')) {
      unsigned char ch = (unsigned char)*p++;
      if (quote && ch == '\\') {
        ch = (unsigned char)*p++;
        if (ch == 'n') ch = '\n';
        else if (ch == 'r') ch = '\r';
        else if (ch == 't') ch = '\t';
        else if (ch != '"' && ch != '\\') return -1;
      } else if (ch < 32) return -1;
      if (n + 1 >= TOKEN_SIZE) return -1;
      t[count][n++] = (char)ch;
    }
    if (quote) {
      if (*p != '"') return -1;
      p++;
      if (*p && !whitespace((unsigned char)*p) && *p != '#') return -1;
    }
    t[count++][n] = 0;
  }
  return count;
}

static bool u32(const char *s, uint32_t max, uint32_t *out)
{
  uint32_t v = 0;
  if (!*s) return false;
  while (*s) {
    if (*s < '0' || *s > '9') return false;
    uint32_t d = (uint32_t)(*s++ - '0');
    if (d > max || v > (max - d) / 10u) return false;
    v = v * 10u + d;
  }
  *out = v; return true;
}
static bool text_copy(char *dst, size_t cap, const char *src)
{
  size_t n = strlen(src);
  if (n >= cap) return false;
  memcpy(dst, src, n + 1); return true;
}

static int hex_digit(char c)
{
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}
static bool hex_value(const char *s, unsigned digits, uint64_t *out)
{
  uint64_t n = 0;
  for (unsigned i = 0; i < digits; i++) {
    int v = hex_digit(s[i]); if (v < 0) return false; n = (n << 4) | (unsigned)v;
  }
  *out = n; return true;
}

static bool parse_record(Level *l, char t[TOKEN_MAX][TOKEN_SIZE], int n, int version)
{
  uint32_t v;
#define NUM(i, dst) do { if (!level_parse_float(t[i], &(dst))) return false; } while (0)
#define INT(i, max, dst) do { if (!u32(t[i], max, &v)) return false; (dst) = v; } while (0)
  if (!strcmp(t[0], "name")) return n == 2 && text_copy(l->name, sizeof l->name, t[1]);
  if (!strcmp(t[0], "objective")) return n == 2 && text_copy(l->objective, sizeof l->objective, t[1]);
  if (!strcmp(t[0], "environment")) {
    if (n != 4) return false;
    NUM(1, l->fog_density); NUM(2, l->kill_y); INT(3, 1, l->legacy_objectives);
    return true;
  }
  if (version >= 4 && !strcmp(t[0], "lighting")) {
    if (n != 6) return false;
    for (int k = 0; k < 3; k++) NUM(1 + k, l->ambient_color[k]);
    NUM(4, l->ambient_intensity); NUM(5, l->lightmap_scale); return true;
  }
  if (version >= 4 && !strcmp(t[0], "bake")) {
    uint32_t algorithm, w, h, count; uint64_t input, mesh;
    if (n != 7 || l->bake || !u32(t[1], LIGHTMAP_ALGORITHM, &algorithm) || algorithm != LIGHTMAP_ALGORITHM ||
        strlen(t[2]) != 16 || strlen(t[3]) != 16 || !hex_value(t[2], 16, &input) || !hex_value(t[3], 16, &mesh) ||
        !u32(t[4], LIGHTMAP_MAX_SIZE, &w) || !u32(t[5], LIGHTMAP_MAX_SIZE, &h) ||
        !u32(t[6], LIGHTMAP_MAX_QUADS, &count)) return false;
    l->bake = lighting_bake_create(w, h, count); if (!l->bake) return false;
    l->bake->input_signature = input; l->bake->mesh_signature = mesh; return true;
  }
  if (version >= 4 && !strcmp(t[0], "chart")) {
    uint32_t index; LevelBake *b = l->bake;
    if (n != 6 || !b || !u32(t[1], b->quad_count - 1, &index) || index != b->written_charts) return false;
    LightChart *c = &b->charts[index];
    INT(2, LIGHTMAP_MAX_SIZE, c->x); INT(3, LIGHTMAP_MAX_SIZE, c->y);
    INT(4, LIGHTMAP_MAX_SIZE, c->w); INT(5, LIGHTMAP_MAX_SIZE, c->h);
    b->written_charts++; return true;
  }
  if (version >= 4 && !strcmp(t[0], "lmfill")) {
    LevelBake *b = l->bake; uint32_t count; uint64_t color;
    if (n != 3 || !b || !u32(t[1], b->width * b->height - b->written_pixels, &count) || !count ||
        strlen(t[2]) != 6 || !hex_value(t[2], 6, &color)) return false;
    for (uint32_t i = 0; i < count; i++) b->pixels[b->written_pixels++] = 0xff000000u | (uint32_t)color;
    return true;
  }
  if (version >= 4 && !strcmp(t[0], "lmdata")) {
    if (n != 2) return false;
    LevelBake *b = l->bake; size_t length = strlen(t[1]);
    if (!b || !length || length % 6 || length / 6 > b->width * b->height - b->written_pixels) return false;
    for (size_t at = 0; at < length; at += 6) {
      uint64_t color; if (!hex_value(t[1] + at, 6, &color)) return false;
      b->pixels[b->written_pixels++] = 0xff000000u | (uint32_t)color;
    }
    return true;
  }
  if(version>=2 && !strcmp(t[0],"sky")) {
    if(n!=3 || !text_copy(l->sky,sizeof l->sky,t[1]))return false;
    NUM(2,l->sky_yaw);return true;
  }
  if(version>=2 && !strcmp(t[0],"texture")) {
    if(n!=4 || l->texture_count>=LEVEL_MAX_TEXTURES)return false;
    LevelTexture *a=&l->textures[l->texture_count++];
    INT(1,65535,a->material);
    return text_copy(a->name,sizeof a->name,t[2]) && text_copy(a->path,sizeof a->path,t[3]);
  }
  if(version>=2 && !strcmp(t[0],"displacement")) {
    if(n!=3)return false;
    uint32_t id,power;
    if(!u32(t[1],0x7ffffffeu,&id)||!u32(t[2],LEVEL_DISP_MAX_POWER,&power))return false;
    LevelDisplacement *d=level_add_displacement(l,id,(int)power);
    if(!d)return false;
    d->rows=0;return true;
  }
  if(version>=2 && !strcmp(t[0],"heightrow")) {
    if(n<4)return false;
    uint32_t id,row;
    if(!u32(t[1],0x7ffffffeu,&id)||!u32(t[2],LEVEL_DISP_STRIDE-1,&row))return false;
    LevelDisplacement *d=level_displacement(l,id);if(!d)return false;
    int size=(1<<d->power)+1;
    if(n!=size+3 || row>=(unsigned)size || (d->rows&(1u<<row)))return false;
    for(int x=0;x<size;x++)NUM(x+3,d->height[row*LEVEL_DISP_STRIDE+x]);
    d->rows|=1u<<row;return true;
  }
  if (version >= 3 && !strcmp(t[0], "convex")) {
    uint32_t id;
    if (n != 2 || !u32(t[1], 0x7ffffffeu, &id))
      return false;
    return level_add_convex(l, id) != NULL;
  }
  if (version >= 3 && !strcmp(t[0], "polypoint")) {
    uint32_t id, index;
    if (n != 6 || !u32(t[1], 0x7ffffffeu, &id) || !u32(t[2], POLY_MAX_VERTS - 1, &index))
      return false;
    LevelConvex *p = level_convex(l, id);
    if (!p || index != (unsigned)p->vertex_count)
      return false;
    for (int k = 0; k < 3; k++)
      NUM(3 + k, p->vertex[index][k]);
    p->vertex_count++;
    return true;
  }
  if (version >= 3 && !strcmp(t[0], "polyface")) {
    uint32_t id, index, count;
    if (n < 8 || !u32(t[1], 0x7ffffffeu, &id) || !u32(t[2], POLY_MAX_FACES - 1, &index) ||
        !u32(t[4], POLY_FACE_VERTS, &count) || n != (int)count + 5)
      return false;
    LevelConvex *p = level_convex(l, id);
    if (!p || index != (unsigned)p->face_count || count < 3)
      return false;
    PolyFace *f = &p->face[p->face_count++];
    f->count = (uint16_t)count;
    INT(3, 65535, f->material);
    for (unsigned j = 0; j < count; j++)
      INT(5 + j, POLY_MAX_VERTS - 1, f->index[j]);
    return true;
  }
  if (version >= 3 && !strcmp(t[0], "uv")) {
    uint32_t id, face;
    if (n != 8 || !u32(t[1], 0x7ffffffeu, &id) || !u32(t[2], POLY_MAX_FACES - 1, &face))
      return false;
    LevelUV *u = level_face_uv(l, id, (int)face);
    if (!u || u->enabled)
      return false;
    u->enabled = 1;
    NUM(3, u->scale[0]);
    NUM(4, u->scale[1]);
    NUM(5, u->offset[0]);
    NUM(6, u->offset[1]);
    NUM(7, u->rotation);
    return true;
  }
  if (version >= 3 && !strcmp(t[0], "editor")) {
    uint32_t id, flags;
    if (n != 3 || !u32(t[1], 0x7ffffffeu, &id) || !u32(t[2], 3, &flags) || !flags)
      return false;
    for (int i = 0; i < l->brush_count; i++)
      if (l->brushes[i].id == id) {
        if (l->brushes[i].editor_flags)
          return false;
        l->brushes[i].editor_flags = (uint8_t)flags;
        return true;
      }
    for (int i = 0; i < l->entity_count; i++)
      if (l->entities[i].id == id) {
        if (l->entities[i].editor_flags)
          return false;
        l->entities[i].editor_flags = (uint8_t)flags;
        return true;
      }
    return false;
  }
  if (!strcmp(t[0], "brush")) {
    if (n != (version>=2?25:24)) return false;
    LevelBrush *b = level_add_brush(l);
    if (!b) return false;
    INT(1, 0x7ffffffeu, b->id);
    if (!text_copy(b->name, sizeof b->name, t[2])) return false;
    for (int k = 0; k < 3; k++) { NUM(3 + k, b->min[k]); NUM(6 + k, b->max[k]); }
    INT(9, 2, b->kind); INT(10, 1, b->solid); INT(11, 1, b->hidden);
    INT(12, 255, b->skip); INT(13, 4, b->fine); INT(14, 255, b->seed);
    for (int k = 0; k < 6; k++) INT(15 + k, 65535, b->tex[k]);
    for (int k = 0; k < 3; k++) NUM(21 + k, b->tint[k]);
    if(version>=2)INT(24,LS_SHAPE_COUNT-1,b->shape);
    return true;
  }
  if (!strcmp(t[0], "detail")) {
    if (n != 50) return false;
    LevelSurface *s = level_add_surface(l);
    if (!s) return false;
    INT(1, 7, s->direction);
    for (int j = 0; j < 4; j++) {
      LevelVertex *p = &s->v[j]; int at = 2 + j * 12;
      for (int k = 0; k < 3; k++) NUM(at + k, p->pos[k]);
      for (int k = 0; k < 4; k++) NUM(at + 3 + k, p->color[k]);
      for (int k = 0; k < 2; k++) NUM(at + 7 + k, p->uv[k]);
      for (int k = 0; k < 3; k++) NUM(at + 9 + k, p->normal[k]);
    }
    return true;
  }
  for (int type = 0; type < LE_TYPE_COUNT; type++) {
    if (strcmp(t[0], level_entity_name(type))) continue;
    static const int fields[] = { 7, 7, 7, 13, 8, 6, 7, 13 };
    if (type == LE_SUN && version < 4) return false;
    if (n != fields[type]) return false;
    LevelEntity *o = level_add_entity(l, type);
    if (!o) return false;
    INT(1, 0x7ffffffeu, o->id);
    if (!text_copy(o->name, sizeof o->name, t[2])) return false;
    for (int k = 0; k < 3; k++) NUM(3 + k, o->pos[k]);
    switch (type) {
    case LE_SPAWN: case LE_CHECKPOINT: NUM(6, o->yaw); break;
    case LE_PICKUP: INT(6, 3, o->item); break;
    case LE_LIGHT:
      for (int k = 0; k < 3; k++) NUM(6 + k, o->color[k]);
      NUM(9, o->radius); INT(10, 1, o->shaft); INT(11, 1, o->flicker); NUM(12, o->shaft_y);
      break;
    case LE_WAYPOINT:
      INT(6, LEVEL_MAX_CHECKPOINTS - 1, o->leg);
      if (!text_copy(o->text, sizeof o->text, t[7])) return false;
      break;
    case LE_GOAL: INT(6, 2, o->mode); break;
    case LE_SUN:
      for (int k = 0; k < 3; k++) { NUM(6 + k, o->direction[k]); NUM(9 + k, o->color[k]); }
      NUM(12, o->intensity); break;
    default: break;
    }
    return true;
  }
  return false;
#undef NUM
#undef INT
}

bool level_read(FILE *f, Level *dst, LevelError *e)
{
  if (e) memset(e, 0, sizeof *e);
  Level l; level_init(&l);
  char line[LINE_SIZE], t[TOKEN_MAX][TOKEN_SIZE];
  unsigned lineno = 0, bytes = 0, meta = 0;
  bool header = false, ended = false;
  int version=0;
  int ch;
  while ((ch = fgetc(f)) != EOF) {
    size_t len = 0;
    lineno++;
    do {
      if (++bytes > LEVEL_MAX_FILE_BYTES) { fail(e, lineno, "map exceeds 64 MiB"); goto bad; }
      if (ch == 0 || (ch != '\n' && len + 1 >= sizeof line)) { fail(e, lineno, "NUL byte or line too long"); goto bad; }
      if (ch == '\n') break;
      line[len++] = (char)ch;
    } while ((ch = fgetc(f)) != EOF);
    line[len] = 0;
    const char *p = line;
    if (lineno == 1 && len >= 3 && (unsigned char)p[0] == 0xef &&
        (unsigned char)p[1] == 0xbb && (unsigned char)p[2] == 0xbf) p += 3;
    int n = tokens(p, t);
    if (n < 0) { fail(e, lineno, "bad quoting, oversized token or too many fields"); goto bad; }
    if (!n) continue;
    if (!header) {
      if (n != 2 || strcmp(t[0], "PANELKA_MAP") ||
          (strcmp(t[1], "1") && strcmp(t[1], "2") && strcmp(t[1], "3") && strcmp(t[1], "4"))) {
        fail(e, lineno, "expected PANELKA_MAP 1, 2, 3 or 4");
        goto bad;
      }
      version=t[1][0]-'0';header = true; continue;
    }
    if (ended) { fail(e, lineno, "data after end record"); goto bad; }
    if (!strcmp(t[0], "end") && n == 1) { ended = true; continue; }
    unsigned bit = !strcmp(t[0], "name") ? 1u : !strcmp(t[0], "objective") ? 2u : !strcmp(t[0], "environment") ? 4u : !strcmp(t[0], "sky") ? 8u : !strcmp(t[0], "lighting") ? 16u : 0u;
    if (bit && (meta & bit)) { fail(e, lineno, "duplicate metadata record"); goto bad; }
    meta |= bit;
    if (!parse_record(&l, t, n, version)) { fail(e, lineno, "invalid '%s' record, count, value or capacity", t[0]); goto bad; }
  }
  if (ferror(f)) { fail(e, lineno, "map read error"); goto bad; }
  if (!header || !ended) { fail(e, lineno, "missing map header or end record (truncated file?)"); goto bad; }
  if (!level_validate(&l, e)) goto bad;
  uint32_t max_id = 0;
  for (int i = 0; i < l.brush_count; i++) if (l.brushes[i].id > max_id) max_id = l.brushes[i].id;
  for (int i = 0; i < l.entity_count; i++) if (l.entities[i].id > max_id) max_id = l.entities[i].id;
  l.next_id = max_id + 1;
  level_free(dst); *dst = l;
  return true;
bad:
  level_free(&l); return false;
}

FILE *level_open_utf8(const char *path, bool write)
{
#ifdef _WIN32
  wchar_t wide[32768];
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 32768)) { errno = EINVAL; return NULL; }
  return _wfopen(wide, write ? L"wb" : L"rb");
#else
  return fopen(path, write ? "wb" : "rb");
#endif
}

bool level_load(const char *path, Level *dst, LevelError *e)
{
  FILE *f = level_open_utf8(path, false);
  if (!f) return fail(e, 0, "cannot open map: %s", strerror(errno));
  bool ok = level_read(f, dst, e);
  fclose(f); return ok;
}

static void quoted(FILE *f, const char *s)
{
  fputc('"', f);
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') { fputc('\\', f); fputc((unsigned char)*s, f); }
    else if (*s == '\n') fputs("\\n", f);
    else if (*s == '\t') fputs("\\t", f);
    else if (*s == '\r') fputs("\\r", f);
    else fputc((unsigned char)*s, f);
  }
  fputc('"', f);
}

static void number(FILE *f, float v)
{
  /* %.9g round-trips binary32. Replace the locale separator without changing
   * process-global locale (the game may have other threads). */
  char b[64]; snprintf(b, sizeof b, "%.9g", (double)v);
  for (char *p = b; *p; p++) if (*p == ',') *p = '.';
  fputc(' ', f); fputs(b, f);
}
static void vector(FILE *f, const float *v, int n) { for (int i = 0; i < n; i++) number(f, v[i]); }

bool level_write(FILE *f, const Level *l, LevelError *e)
{
  if (!level_validate(l, e)) return false;
  bool modern = l->bake || lighting_sun(l) || l->ambient_color[0] != .68f || l->ambient_color[1] != .76f ||
                l->ambient_color[2] != 1 || l->ambient_intensity != .24f || l->lightmap_scale != .5f;
  fprintf(f, "PANELKA_MAP %d\n# Metres, Y up, yaw radians. See docs/MAP_FORMAT.md.\nname ", modern ? 4 : 3);
  quoted(f, l->name); fputs("\nobjective ", f); quoted(f, l->objective);
  fputs("\nenvironment", f); number(f, l->fog_density); number(f, l->kill_y);
  fprintf(f, " %d\n", l->legacy_objectives ? 1 : 0);
  if (modern) {
    fputs("lighting", f); vector(f, l->ambient_color, 3); number(f, l->ambient_intensity); number(f, l->lightmap_scale); fputc('\n', f);
  }
  if(l->sky[0]){fputs("sky ",f);quoted(f,l->sky);number(f,l->sky_yaw);fputc('\n',f);}
  for(int i=0;i<l->texture_count;i++) {
    const LevelTexture *t=&l->textures[i];fprintf(f,"texture %u ",t->material);quoted(f,t->name);fputc(' ',f);quoted(f,t->path);fputc('\n',f);
  }
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    fprintf(f, "brush %u ", b->id); quoted(f, b->name);
    vector(f, b->min, 3); vector(f, b->max, 3);
    fprintf(f, " %u %u %u %u %u %u", b->kind, b->solid, b->hidden, b->skip, b->fine, b->seed);
    for (int k = 0; k < 6; k++) fprintf(f, " %u", b->tex[k]);
    vector(f, b->tint, 3); fprintf(f," %u\n",b->shape);
  }
  for (int i = 0; i < l->convex_count; i++) {
    const LevelConvex *p = &l->convex[i];
    fprintf(f, "convex %u\n", p->brush_id);
    for (int j = 0; j < p->vertex_count; j++) {
      fprintf(f, "polypoint %u %d", p->brush_id, j);
      vector(f, p->vertex[j], 3);
      fputc('\n', f);
    }
    for (int j = 0; j < p->face_count; j++) {
      const PolyFace *a = &p->face[j];
      fprintf(f, "polyface %u %d %u %u", p->brush_id, j, a->material, a->count);
      for (int k = 0; k < a->count; k++)
        fprintf(f, " %u", a->index[k]);
      fputc('\n', f);
    }
  }
  for (int i = 0; i < l->brush_count; i++) {
    const LevelBrush *b = &l->brushes[i];
    const LevelConvex *p = level_convex_const(l, b->id);
    int count = p ? p->face_count : 6;
    for (int j = 0; j < count; j++) {
      const LevelUV *u = p ? &p->face[j].uv : &b->uv[j];
      if (!u->enabled)
        continue;
      fprintf(f, "uv %u %d", b->id, j);
      vector(f, u->scale, 2);
      vector(f, u->offset, 2);
      number(f, u->rotation);
      fputc('\n', f);
    }
  }
  for(int i=0;i<l->displacement_count;i++) {
    const LevelDisplacement *d=&l->displacements[i];int n=(1<<d->power)+1;
    fprintf(f,"displacement %u %u\n",d->brush_id,d->power);
    for(int z=0;z<n;z++) {
      fprintf(f,"heightrow %u %d",d->brush_id,z);
      for(int x=0;x<n;x++)number(f,d->height[z*LEVEL_DISP_STRIDE+x]);
      fputc('\n',f);
    }
  }
  for (int i = 0; i < l->entity_count; i++) {
    const LevelEntity *o = &l->entities[i];
    fprintf(f, "%s %u ", level_entity_name(o->type), o->id); quoted(f, o->name);
    vector(f, o->pos, 3);
    switch (o->type) {
    case LE_SPAWN: case LE_CHECKPOINT: number(f, o->yaw); break;
    case LE_PICKUP: fprintf(f, " %d", o->item); break;
    case LE_LIGHT:
      vector(f, o->color, 3); number(f, o->radius);
      fprintf(f, " %d %d", o->shaft, o->flicker); number(f, o->shaft_y); break;
    case LE_WAYPOINT: fprintf(f, " %d ", o->leg); quoted(f, o->text); break;
    case LE_GOAL: fprintf(f, " %d", o->mode); break;
    case LE_SUN: vector(f, o->direction, 3); vector(f, o->color, 3); number(f, o->intensity); break;
    default: break;
    }
    fputc('\n', f);
  }
  for (int i = 0; i < l->brush_count; i++)
    if (l->brushes[i].editor_flags)
      fprintf(f, "editor %u %u\n", l->brushes[i].id, l->brushes[i].editor_flags);
  for (int i = 0; i < l->entity_count; i++)
    if (l->entities[i].editor_flags)
      fprintf(f, "editor %u %u\n", l->entities[i].id, l->entities[i].editor_flags);
  for (int i = 0; i < l->surface_count; i++) {
    const LevelSurface *s = &l->surfaces[i];
    fprintf(f, "detail %u", s->direction);
    for (int j = 0; j < 4; j++) {
      const LevelVertex *v = &s->v[j];
      vector(f, v->pos, 3); vector(f, v->color, 4); vector(f, v->uv, 2); vector(f, v->normal, 3);
    }
    fputc('\n', f);
  }
  if (l->bake) {
    const LevelBake *b = l->bake;
    fprintf(f, "bake %u %016" PRIx64 " %016" PRIx64 " %u %u %u\n", b->algorithm,
            b->input_signature, b->mesh_signature, b->width, b->height, b->quad_count);
    for (uint32_t i = 0; i < b->quad_count; i++) {
      const LightChart *c = &b->charts[i]; fprintf(f, "chart %u %u %u %u %u\n", i, c->x, c->y, c->w, c->h);
    }
    uint32_t count = b->width * b->height, at = 0;
    while (at < count) {
      uint32_t run = 1; while (at + run < count && b->pixels[at + run] == b->pixels[at]) run++;
      if (run >= 4) { fprintf(f, "lmfill %u %06x\n", run, (unsigned)(b->pixels[at] & 0xffffffu)); at += run; }
      else {
        fputs("lmdata ", f); unsigned n = 0;
        do {
          fprintf(f, "%06x", (unsigned)(b->pixels[at++] & 0xffffffu)); n++;
          run = 1; while (at + run < count && b->pixels[at + run] == b->pixels[at] && run < 4) run++;
        } while (at < count && n < 40 && run < 4);
        fputc('\n', f);
      }
    }
  }
  fputs("end\n", f);
  return !ferror(f) || fail(e, 0, "map write error");
}

bool level_save(const char *path, const Level *l, LevelError *e)
{
  if (!level_validate(l, e)) return false;
  FILE *f = level_open_utf8(path, true);
  if (!f) return fail(e, 0, "cannot create map: %s", strerror(errno));
  bool ok = level_write(f, l, e);
  if (fclose(f) != 0) ok = fail(e, 0, "map close/write error: %s", strerror(errno));
  return ok;
}
