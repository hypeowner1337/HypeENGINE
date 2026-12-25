#include "view.h"
#include "geometry.h"
#include <float.h>
#include <math.h>

static float dot(const float a[3], const float b[3]) { return a[0]*b[0]+a[1]*b[1]+a[2]*b[2]; }
static void cross(const float a[3], const float b[3], float c[3])
{
  c[0]=a[1]*b[2]-a[2]*b[1]; c[1]=a[2]*b[0]-a[0]*b[2]; c[2]=a[0]*b[1]-a[1]*b[0];
}
void ev_basis(const EdView *v, float r[3], float u[3], float f[3])
{
  if (v->type == ED_PERSPECTIVE) {
    float cp=cosf(v->pitch);
    r[0]=cosf(v->yaw); r[1]=0; r[2]=sinf(v->yaw);
    f[0]=sinf(v->yaw)*cp; f[1]=sinf(v->pitch); f[2]=-cosf(v->yaw)*cp;
    cross(r,f,u); return;
  }
  for (int k=0;k<3;k++) r[k]=u[k]=f[k]=0;
  if (v->type == ED_TOP) { r[0]=1; u[2]=-1; f[1]=-1; }
  else if (v->type == ED_FRONT) { r[0]=1; u[1]=1; f[2]=-1; }
  else { r[2]=-1; u[1]=1; f[0]=-1; }
}
bool ev_project(const EdView *v, const float p[3], float *x, float *y, float *depth)
{
  float r[3],u[3],f[3],d[3]; ev_basis(v,r,u,f);
  const float *origin=v->type==ED_PERSPECTIVE?v->eye:v->center;
  for(int k=0;k<3;k++) d[k]=p[k]-origin[k];
  float z=dot(d,f), scale;
  if(v->type==ED_PERSPECTIVE) {
    if(z<0.05f) return false;
    scale=(float)v->height/(2.0f*tanf(0.5f)*z);
  } else scale=(float)v->height/(2.0f*v->half_height);
  *x=(float)v->x+(float)v->width*0.5f+dot(d,r)*scale;
  *y=(float)v->y+(float)v->height*0.5f-dot(d,u)*scale;
  if(depth) *depth=z;
  return true;
}
void ev_ray(const EdView *v,float x,float y,float o[3],float d[3])
{
  float r[3],u[3],f[3]; ev_basis(v,r,u,f);
  float sx=(2.0f*(x-(float)v->x)-(float)v->width)/(float)v->height;
  float sy=(float)v->height-2.0f*(y-(float)v->y); sy/=(float)v->height;
  for(int k=0;k<3;k++) {
    if(v->type==ED_PERSPECTIVE) { o[k]=v->eye[k]; d[k]=f[k]+tanf(0.5f)*(sx*r[k]+sy*u[k]); }
    else { o[k]=v->center[k]+v->half_height*(sx*r[k]+sy*u[k])-f[k]*16384; d[k]=f[k]; }
  }
  float len=sqrtf(dot(d,d)); for(int k=0;k<3;k++) d[k]/=len;
}
bool ev_plane(const EdView *v,float x,float y,const float p[3],const float n[3],float out[3])
{
  float o[3],d[3],diff[3]; ev_ray(v,x,y,o,d);
  float den=dot(d,n); if(fabsf(den)<1e-6f) return false;
  for(int k=0;k<3;k++) diff[k]=p[k]-o[k];
  float t=dot(diff,n)/den;
  if(t<0) return false;
  for(int k=0;k<3;k++) out[k]=o[k]+d[k]*t;
  return true;
}
bool ev_box_ray(const float o[3],const float d[3],const float lo[3],const float hi[3],float *distance)
{
  float near=0,far=FLT_MAX;
  for(int k=0;k<3;k++) {
    if(fabsf(d[k])<1e-8f) { if(o[k]<lo[k]||o[k]>hi[k]) return false; continue; }
    float a=(lo[k]-o[k])/d[k],b=(hi[k]-o[k])/d[k];
    if(a>b) { float t=a;a=b;b=t; }
    if(a>near) near=a;
    if(b<far) far=b;
    if(near>far) return false;
  }
  *distance=near; return true;
}
static float rect_score(const EdView *v,const float lo[3],const float hi[3],float x,float y)
{
  float a=FLT_MAX,b=FLT_MAX,c=-FLT_MAX,d=-FLT_MAX;
  for(int j=0;j<8;j++) {
    float p[3]; for(int k=0;k<3;k++) p[k]=(j>>k&1)?hi[k]:lo[k];
    float sx,sy; if(!ev_project(v,p,&sx,&sy,NULL)) continue;
    a=fminf(a,sx);b=fminf(b,sy);c=fmaxf(c,sx);d=fmaxf(d,sy);
  }
  if(x<a-5||x>c+5||y<b-5||y>d+5) return FLT_MAX;
  float edge=fminf(fminf(fabsf(x-a),fabsf(x-c)),fminf(fabsf(y-b),fabsf(y-d)));
  float area=(c-a+1)*(d-b+1);
  return edge<=5?edge+area*0.000001f:100+area*0.00001f;
}
uint32_t ev_pick(const EdView *v,const EdDocument *doc,float x,float y,bool colliders)
{
  float o[3],d[3],best=FLT_MAX; ev_ray(v,x,y,o,d); uint32_t id=0;
  for(int i=0;i<doc->level.brush_count;i++) {
    const LevelBrush *b = &doc->level.brushes[i];
    if (!ed_selectable(doc, b->id))
      continue;
    if (b->hidden && !colliders)
      continue;
    float score;
    if (v->type == ED_PERSPECTIVE) {
      if (!geo_pick(b, level_displacement_const(&doc->level, b->id), level_convex_const(&doc->level, b->id),
                    o, d, &score, NULL))
        continue;
    } else {
      score=rect_score(v,b->min,b->max,x,y);
      if(b->shape!=LS_BOX && score<FLT_MAX) {
        float at;
        if (!geo_pick(b, level_displacement_const(&doc->level, b->id), level_convex_const(&doc->level, b->id),
                      o, d, &at, NULL))
          continue;
      }
    }
    if(score<best) { best=score;id=b->id; }
  }
  for(int i=0;i<doc->level.entity_count;i++) {
    const LevelEntity *e = &doc->level.entities[i];
    if (!ed_selectable(doc, e->id))
      continue;
    float sx,sy,z;
    if(!ev_project(v,e->pos,&sx,&sy,&z)) continue;
    float dd=hypotf(sx-x,sy-y);
    if(dd>12) continue;
    float score=-20+dd;
    if(score<best) {best=score;id=e->id;}
  }
  return id;
}
static float segment_distance(float x,float y,float ax,float ay,float bx,float by)
{
  float dx=bx-ax,dy=by-ay,len=dx*dx+dy*dy;
  if(len<16) return FLT_MAX;
  float t=((x-ax)*dx+(y-ay)*dy)/len;
  if(t<0.15f||t>1.15f) return FLT_MAX;
  return hypotf(x-ax-t*dx,y-ay-t*dy);
}
int ev_axis_hit(const EdView *v,const float c[3],float length,float x,float y)
{
  float sx,sy; if(!ev_project(v,c,&sx,&sy,NULL)) return -1;
  float best=9; int axis=-1;
  for(int k=0;k<3;k++) {
    float p[3]={c[0],c[1],c[2]},px,py;p[k]+=length;
    if(!ev_project(v,p,&px,&py,NULL)) continue;
    float d=segment_distance(x,y,sx,sy,px,py);
    if(d<best) {best=d;axis=k;}
  }
  return axis;
}
void ev_frame(EdView *v,const float lo[3],const float hi[3])
{
  float radius=0;
  for(int k=0;k<3;k++) {v->center[k]=(lo[k]+hi[k])*0.5f;radius+=powf(hi[k]-lo[k],2);}
  radius=fmaxf(2,sqrtf(radius)*0.5f);
  v->half_height=radius*1.2f;
  float r[3],u[3],f[3];ev_basis(v,r,u,f);
  for(int k=0;k<3;k++) v->eye[k]=v->center[k]-f[k]*(radius/tanf(0.5f)*1.15f);
}
