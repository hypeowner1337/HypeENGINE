#include "geometry.h"
#include "poly.h"
#include <float.h>
#include <math.h>
#include <string.h>

static float clipf(float x, float a, float b) { return fmaxf(a, fminf(x, b)); }
static void normalise(float n[3])
{
  float len = sqrtf(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]);
  if (len > 1e-10f) for (int k=0;k<3;k++) n[k]/=len;
}
static void triangle_normal(const float a[3],const float b[3],const float c[3],float n[3])
{
  float u[3],v[3];for(int k=0;k<3;k++){u[k]=b[k]-a[k];v[k]=c[k]-a[k];}
  n[0]=u[1]*v[2]-u[2]*v[1];n[1]=u[2]*v[0]-u[0]*v[2];n[2]=u[0]*v[1]-u[1]*v[0];normalise(n);
}
const char *geo_shape_name(int s)
{
  static const char *const names[] = {
      "Box",          "Ramp uphill +X", "Ramp uphill -X", "Ramp uphill +Z", "Ramp uphill -Z",
      "Displacement", "Convex solid"};
  return s>=0&&s<LS_SHAPE_COUNT?names[s]:"Unknown shape";
}
static float sample(const LevelDisplacement *d,int x,int z)
{
  int n=1<<d->power;
  x=x<0?0:x>n?n:x;z=z<0?0:z>n?n:z;
  return d->height[z*LEVEL_DISP_STRIDE+x];
}
static void disp_point(const float lo[3],const float hi[3],const LevelDisplacement *d,int x,int z,float p[3])
{
  float n=(float)(1<<d->power);
  p[0]=lo[0]+(hi[0]-lo[0])*(float)x/n;
  p[1]=lo[1]+(hi[1]-lo[1])*sample(d,x,z);
  p[2]=lo[2]+(hi[2]-lo[2])*(float)z/n;
}
static void disp_normal(const float lo[3],const float hi[3],const LevelDisplacement *d,int x,int z,float n[3])
{
  int m=1<<d->power,x0=x?x-1:x,x1=x<m?x+1:x,z0=z?z-1:z,z1=z<m?z+1:z;
  n[0]=-(hi[1]-lo[1])*(sample(d,x1,z)-sample(d,x0,z))/((hi[0]-lo[0])*(float)(x1-x0)/(float)m);
  n[1]=1;
  n[2]=-(hi[1]-lo[1])*(sample(d,x,z1)-sample(d,x,z0))/((hi[2]-lo[2])*(float)(z1-z0)/(float)m);
  normalise(n);
}
float geo_top(const float lo[3],const float hi[3],int s,const LevelDisplacement *d,float x,float z,float normal[3])
{
  /* A box's support is its stored upper plane, not lo + (hi - lo).
   * Cancellation there can leave the feet one ULP inside the same box. */
  if(s==LS_BOX){if(normal){normal[0]=normal[2]=0;normal[1]=1;}return hi[1];}
  float u=clipf((x-lo[0])/(hi[0]-lo[0]),0,1),v=clipf((z-lo[2])/(hi[2]-lo[2]),0,1),h=1,dx=0,dz=0;
  switch(s){
    case LS_RAMP_XP:h=u;dx=1;break;
    case LS_RAMP_XN:h=1-u;dx=-1;break;
    case LS_RAMP_ZP:h=v;dz=1;break;
    case LS_RAMP_ZN:h=1-v;dz=-1;break;
    case LS_DISPLACEMENT:
      if(d){
        int m=1<<d->power,ix=(int)fminf((float)m-1,floorf(u*m)),iz=(int)fminf((float)m-1,floorf(v*m));
        float a=u*m-ix,b=v*m-iz,h00=sample(d,ix,iz),h10=sample(d,ix+1,iz),h01=sample(d,ix,iz+1),h11=sample(d,ix+1,iz+1);
        if(a>=b){dx=h10-h00;dz=h11-h10;h=h00+dx*a+dz*b;}
        else{dx=h11-h01;dz=h01-h00;h=h00+dx*a+dz*b;}
        dx*=m;dz*=m;
      }
      break;
    default:break;
  }
  if(normal){normal[0]=-dx*(hi[1]-lo[1])/(hi[0]-lo[0]);normal[1]=1;normal[2]=-dz*(hi[1]-lo[1])/(hi[2]-lo[2]);normalise(normal);}
  /* Endpoints must agree bit-for-bit with neighbouring flat supports. */
  return h==1?hi[1]:h==0?lo[1]:lo[1]+h*(hi[1]-lo[1]);
}

/* Clip a triangle in XYZ against one X/Z half-plane. Heights are interpolated
 * at the intersections, so even extrema on a cell diagonal are exact. */
static int clip_polygon(const float in[10][3],int count,float out[10][3],int axis,float edge,bool upper)
{
  int n=0;
  for(int i=0;i<count;i++){
    const float *a=in[i],*b=in[(i+1)%count];
    bool ia=upper?a[axis]<=edge:a[axis]>=edge,ib=upper?b[axis]<=edge:b[axis]>=edge;
    if(ia){memcpy(out[n++],a,3*sizeof(float));}
    if(ia!=ib){float t=(edge-a[axis])/(b[axis]-a[axis]);for(int k=0;k<3;k++)out[n][k]=a[k]+(b[k]-a[k])*t;n++;}
  }
  return n;
}
float geo_top_max(const float lo[3],const float hi[3],int s,const LevelDisplacement *d,
                  float x0,float z0,float x1,float z1,float normal[3])
{
  x0=fmaxf(lo[0],x0);z0=fmaxf(lo[2],z0);x1=fminf(hi[0],x1);z1=fminf(hi[2],z1);
  if(x0>x1||z0>z1)return -FLT_MAX;
  if(s!=LS_DISPLACEMENT||!d){
    float x=s==LS_RAMP_XN?x0:x1,z=s==LS_RAMP_ZN?z0:z1;
    return geo_top(lo,hi,s,d,x,z,normal);
  }
  int m=1<<d->power;
  int ix0=(int)clipf(floorf((x0-lo[0])/(hi[0]-lo[0])*m),0,(float)m-1);
  int ix1=(int)clipf(floorf((x1-lo[0])/(hi[0]-lo[0])*m),0,(float)m-1);
  int iz0=(int)clipf(floorf((z0-lo[2])/(hi[2]-lo[2])*m),0,(float)m-1);
  int iz1=(int)clipf(floorf((z1-lo[2])/(hi[2]-lo[2])*m),0,(float)m-1);
  float best=-FLT_MAX;
  static const int tri[2][3]={{0,1,2},{0,2,3}};
  for(int z=iz0;z<=iz1;z++)for(int x=ix0;x<=ix1;x++){
    float c[4][3];disp_point(lo,hi,d,x,z,c[0]);disp_point(lo,hi,d,x,z+1,c[1]);disp_point(lo,hi,d,x+1,z+1,c[2]);disp_point(lo,hi,d,x+1,z,c[3]);
    for(int t=0;t<2;t++){
      float a[10][3],b[10][3];for(int j=0;j<3;j++)memcpy(a[j],c[tri[t][j]],sizeof a[j]);
      int n=clip_polygon(a,3,b,0,x0,false);if(!n)continue;
      n=clip_polygon(b,n,a,0,x1,true);if(!n)continue;
      n=clip_polygon(a,n,b,2,z0,false);if(!n)continue;
      n=clip_polygon(b,n,a,2,z1,true);
      for(int j=0;j<n;j++)if(a[j][1]>best){best=a[j][1];if(normal)triangle_normal(c[tri[t][0]],c[tri[t][1]],c[tri[t][2]],normal);}
    }
  }
  return best;
}
bool geo_body_touches(const float lo[3],const float hi[3],int s,const LevelDisplacement *d,const float p[3],float r,float tall)
{
  if(p[0]-r>=hi[0]||p[0]+r<=lo[0]||p[2]-r>=hi[2]||p[2]+r<=lo[2]||p[1]+tall<=lo[1]||p[1]>=hi[1])return false;
  /* Same contact tolerance for flat, ramp and convex support. A one-ULP
   * floor contact must not become a horizontal wall penetration. */
  return p[1]<(s==LS_BOX?hi[1]:geo_top_max(lo,hi,s,d,p[0]-r,p[2]-r,p[0]+r,p[2]+r,NULL))-1e-5f;
}

static bool emit(const LevelBrush *b,GeoQuad *q,GeoVisitor visit,void *ctx,bool smooth)
{
  if (q->face < 6 && (b->skip & (1u << q->face)))
    return true;
  q->material = b->tex[q->face];
  float n[3],u[3],v[3];
  for(int k=0;k<3;k++){u[k]=q->p[1][k]-q->p[0][k]+q->p[2][k]-q->p[3][k];v[k]=q->p[3][k]-q->p[0][k]+q->p[2][k]-q->p[1][k];}
  n[0]=u[1]*v[2]-u[2]*v[1];n[1]=u[2]*v[0]-u[0]*v[2];n[2]=u[0]*v[1]-u[1]*v[0];
  if(n[0]*n[0]+n[1]*n[1]+n[2]*n[2]<1e-14f)return true;
  normalise(n);
  if(!smooth)for(int i=0;i<4;i++)memcpy(q->normal[i],n,sizeof n);
  return visit(q,ctx);
}
bool geo_visit_full(const LevelBrush *b, const LevelDisplacement *d, const LevelConvex *poly,
                    GeoVisitor visit, void *ctx) {
  if (b->shape == LS_CONVEX) {
    if (!poly)
      return false;
    for (int f = 0; f < poly->face_count; f++) {
      const PolyFace *s = &poly->face[f];
      float normal[3], distance;
      if (!poly_plane(poly, f, normal, &distance))
        return false;
      for (int j = 1; j < s->count - 1; j++) {
        int index[4] = {0, j, j + 1, j + 1};
        GeoQuad q = {.face = f, .material = s->material};
        for (int k = 0; k < 4; k++) {
          memcpy(q.p[k], poly->vertex[s->index[index[k]]], sizeof q.p[k]);
          memcpy(q.normal[k], normal, sizeof normal);
        }
        if (!visit(&q, ctx))
          return false;
      }
    }
    return true;
  }
  static const int face[6][4]={{5,1,3,7},{0,4,6,2},{6,7,3,2},{0,1,5,4},{4,5,7,6},{1,0,2,3}};
  static const float uv[4][2]={{0,0},{1,0},{1,1},{0,1}};
  float c[8][3];
  for(int i=0;i<8;i++){
    c[i][0]=i&1?b->max[0]:b->min[0];c[i][2]=i&4?b->max[2]:b->min[2];
    c[i][1]=i&2?geo_top(b->min,b->max,b->shape,d,c[i][0],c[i][2],NULL):b->min[1];
  }
  for(int f=0;f<6;f++){
    if(b->shape==LS_DISPLACEMENT&&d&&f!=3)continue;
    GeoQuad q={.face=f};memcpy(q.uv,uv,sizeof uv);
    for(int j=0;j<4;j++)memcpy(q.p[j],c[face[f][j]],sizeof q.p[j]);
    if(!emit(b,&q,visit,ctx,false))return false;
  }
  if(b->shape!=LS_DISPLACEMENT||!d)return true;
  int m=1<<d->power;
  for(int z=0;z<m;z++)for(int x=0;x<m;x++){
    int xx[4]={x,x,x+1,x+1},zz[4]={z,z+1,z+1,z};GeoQuad q={.face=2};
    for(int j=0;j<4;j++){
      disp_point(b->min,b->max,d,xx[j],zz[j],q.p[j]);disp_normal(b->min,b->max,d,xx[j],zz[j],q.normal[j]);
      q.uv[j][0]=(float)xx[j]/m;q.uv[j][1]=1-(float)zz[j]/m;
    }
    if(!emit(b,&q,visit,ctx,true))return false;
  }
  for(int edge=0;edge<4;edge++)for(int i=0;i<m;i++){
    int x0=0,x1=0,z0=0,z1=0;
    if(edge==0){x0=x1=m;z0=i+1;z1=i;}
    if(edge==1){x0=x1=0;z0=i;z1=i+1;}
    if(edge==2){z0=z1=m;x0=i;x1=i+1;}
    if(edge==3){z0=z1=0;x0=i+1;x1=i;}
    GeoQuad q={.face=edge<2?edge:edge+2};memcpy(q.uv,uv,sizeof uv);
    disp_point(b->min,b->max,d,x0,z0,q.p[3]);disp_point(b->min,b->max,d,x1,z1,q.p[2]);
    memcpy(q.p[0],q.p[3],sizeof q.p[0]);memcpy(q.p[1],q.p[2],sizeof q.p[1]);q.p[0][1]=q.p[1][1]=b->min[1];
    if(!emit(b,&q,visit,ctx,false))return false;
  }
  return true;
}

typedef struct {
  const float *o, *d;
  float best;
  int face;
} Ray;
static bool ray_quad(const GeoQuad *q,void *ctx)
{
  Ray *r=ctx;static const int tri[2][3]={{0,1,2},{0,2,3}};
  for(int t=0;t<2;t++){
    const float *a=q->p[tri[t][0]],*b=q->p[tri[t][1]],*c=q->p[tri[t][2]];
    float e1[3],e2[3],p[3],v[3],s[3];for(int k=0;k<3;k++){e1[k]=b[k]-a[k];e2[k]=c[k]-a[k];s[k]=r->o[k]-a[k];}
    p[0]=r->d[1]*e2[2]-r->d[2]*e2[1];p[1]=r->d[2]*e2[0]-r->d[0]*e2[2];p[2]=r->d[0]*e2[1]-r->d[1]*e2[0];
    float det=e1[0]*p[0]+e1[1]*p[1]+e1[2]*p[2];if(fabsf(det)<1e-8f)continue;
    float u=(s[0]*p[0]+s[1]*p[1]+s[2]*p[2])/det;if(u<0||u>1)continue;
    v[0]=s[1]*e1[2]-s[2]*e1[1];v[1]=s[2]*e1[0]-s[0]*e1[2];v[2]=s[0]*e1[1]-s[1]*e1[0];
    float w=(r->d[0]*v[0]+r->d[1]*v[1]+r->d[2]*v[2])/det;if(w<0||u+w>1)continue;
    float at = (e2[0] * v[0] + e2[1] * v[1] + e2[2] * v[2]) / det;
    if (at >= 0 && at < r->best) {
      r->best = at;
      r->face = q->face;
    }
  }
  return true;
}
bool geo_ray(const LevelBrush *b,const LevelDisplacement *d,const float o[3],const float dir[3],float *distance)
{
  float near=0,far=FLT_MAX;
  for(int k=0;k<3;k++){
    if(fabsf(dir[k])<1e-8f){if(o[k]<b->min[k]||o[k]>b->max[k])return false;continue;}
    float a=(b->min[k]-o[k])/dir[k],z=(b->max[k]-o[k])/dir[k];if(a>z){float tmp=a;a=z;z=tmp;}near=fmaxf(near,a);far=fminf(far,z);if(near>far)return false;
  }
  if(b->shape==LS_BOX){if(distance)*distance=near;return true;}
  Ray r = {o, dir, FLT_MAX, -1};
  /* Skip flags hide visuals, not collision/picking. */
  LevelBrush visible=*b;visible.skip=0;
  geo_visit(&visible,d,ray_quad,&r);if(r.best==FLT_MAX)return false;
  if(distance)*distance=r.best;
  return true;
}

bool geo_visit(const LevelBrush *b, const LevelDisplacement *d, GeoVisitor visit, void *ctx) {
  return geo_visit_full(b, d, NULL, visit, ctx);
}
bool geo_pick(const LevelBrush *b, const LevelDisplacement *d, const LevelConvex *p, const float o[3],
              const float dir[3], float *distance, int *face) {
  float near = 0, far = FLT_MAX;
  for (int k = 0; k < 3; k++) {
    if (fabsf(dir[k]) < 1e-8f) {
      if (o[k] < b->min[k] || o[k] > b->max[k])
        return false;
      continue;
    }
    float a = (b->min[k] - o[k]) / dir[k], z = (b->max[k] - o[k]) / dir[k];
    if (a > z) {
      float t = a;
      a = z;
      z = t;
    }
    near = fmaxf(near, a);
    far = fminf(far, z);
    if (near > far)
      return false;
  }
  Ray r = {o, dir, FLT_MAX, -1};
  LevelBrush visible = *b;
  visible.skip = 0;
  geo_visit_full(&visible, d, p, ray_quad, &r);
  if (r.best == FLT_MAX)
    return false;
  if (distance)
    *distance = r.best;
  if (face)
    *face = r.face;
  return true;
}
