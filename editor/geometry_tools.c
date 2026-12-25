/* Portable editor tools, including their real Undo transactions. */
#include "model.h"
#include "geometry.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

static bool only_brushes(EdDocument *d,int allowed)
{
  if(!d->selected_count)return false;
  for(int i=0;i<d->selected_count;i++){
    const LevelBrush *b=ed_brush(d,d->selected[i]);
    if(!b || b->kind!=LB_SOLID || b->shape>=LS_SHAPE_COUNT || !(allowed&(1<<b->shape)))return false;
  }
  return true;
}
static void remove_grids(EdDocument *d)
{
  int count=0;
  for(int i=0;i<d->level.displacement_count;i++)
    if(!ed_selected(d,d->level.displacements[i].brush_id))d->level.displacements[count++]=d->level.displacements[i];
  d->level.displacement_count=count;
  count = 0;
  for (int i = 0; i < d->level.convex_count; i++)
    if (!ed_selected(d, d->level.convex[i].brush_id))
      d->level.convex[count++] = d->level.convex[i];
  d->level.convex_count = count;
}
bool ed_set_shape(EdDocument *d,int shape)
{
  if(shape<LS_BOX || shape>LS_RAMP_ZN || !only_brushes(d,(1<<LS_SHAPE_COUNT)-1) || !ed_begin(d))return false;
  remove_grids(d);
  for(int i=0;i<d->selected_count;i++)ed_brush(d,d->selected[i])->shape=(uint8_t)shape;
  ed_commit(d);return true;
}
bool ed_make_ramp(EdDocument *d,const float lo[3],const float hi[3],int shape,int material)
{
  if(shape<LS_RAMP_XP || shape>LS_RAMP_ZN)return false;
  /* ed_make_brush owns the one transaction. Shape is assigned before its commit
   * by using our own small creation path here. */
  for(int k=0;k<3;k++)if(!isfinite(lo[k])||!isfinite(hi[k])||hi[k]-lo[k]<0.025f)return false;
  if(!level_material_valid(material)||(material>=LEVEL_TEXTURE_FIRST&&!level_texture(&d->level,material))||!ed_begin(d))return false;
  LevelBrush *b=level_add_brush(&d->level);
  if(!b){ed_cancel(d);return false;}
  memcpy(b->min,lo,sizeof b->min);memcpy(b->max,hi,sizeof b->max);
  b->shape=(uint8_t)shape;for(int k=0;k<6;k++)b->tex[k]=(uint16_t)material;
  snprintf(b->name,sizeof b->name,"%s",geo_shape_name(shape));d->selected_count=1;d->selected[0]=b->id;
  ed_commit(d);return true;
}
bool ed_make_hollow(EdDocument *d,float t)
{
  if(!isfinite(t)||fabsf(t)<0.025f || !only_brushes(d,1<<LS_BOX) ||
     d->level.brush_count+5*d->selected_count>LEVEL_MAX_BRUSHES)return false;
  for(int i=0;i<d->selected_count;i++){
    const LevelBrush *b=ed_brush(d,d->selected[i]);
    for(int k=0;k<3;k++){
      if(t>0 && b->max[k]-b->min[k]-2*t<0.025f)return false;
      if(t<0 && (b->min[k]+t < -LEVEL_MAX_COORD || b->max[k]-t>LEVEL_MAX_COORD))return false;
    }
  }
  if(!ed_begin(d))return false;
  int count=d->selected_count;
  /* Copy only selected sources: adding walls may reallocate the brush array. */
  LevelBrush *source=malloc((size_t)count*sizeof *source);
  if(!source){ed_cancel(d);return false;}
  for(int i=0;i<count;i++)source[i]=*ed_brush(d,d->selected[i]);
  int kept=0;
  for(int i=0;i<d->level.brush_count;i++)if(!ed_selected(d,d->level.brushes[i].id))d->level.brushes[kept++]=d->level.brushes[i];
  d->level.brush_count=kept;d->selected_count=0;
  for(int i=0;i<count;i++){
    const LevelBrush *b=&source[i];float outer0[3],outer1[3],inner0[3],inner1[3];
    for(int k=0;k<3;k++){
      outer0[k]=b->min[k]+fminf(t,0);outer1[k]=b->max[k]-fminf(t,0);
      inner0[k]=b->min[k]+fmaxf(t,0);inner1[k]=b->max[k]-fmaxf(t,0);
    }
    for(int f=0;f<6;f++){
      float a[3],z[3];memcpy(a,outer0,sizeof a);memcpy(z,outer1,sizeof z);
      int axis=f/2;bool positive=(f%2)==0;
      if(positive)a[axis]=inner1[axis];else z[axis]=inner0[axis];
      /* Y slabs cover the corners, then X walls, then Z walls fill the gaps. */
      if(axis!=1){a[1]=inner0[1];z[1]=inner1[1];}
      if(axis==2){a[0]=inner0[0];z[0]=inner1[0];}
      LevelBrush *wall=level_add_brush(&d->level);
      if(!wall){free(source);ed_cancel(d);return false;}
      uint32_t id=wall->id;*wall=*b;wall->id=id;wall->skip=0;
      memcpy(wall->min,a,sizeof a);memcpy(wall->max,z,sizeof z);
      static const char *const side[]={"east","west","ceiling","floor","south","north"};
      snprintf(wall->name,sizeof wall->name,"Hollow %.40s / %s",b->name,side[f]);
      d->selected[d->selected_count++]=id;
    }
  }
  free(source);ed_commit(d);return true;
}
bool ed_make_displacement(EdDocument *d,int power)
{
  if(power<2 || power>LEVEL_DISP_MAX_POWER || !only_brushes(d,(1<<LS_DISPLACEMENT)-1) ||
     d->level.displacement_count+d->selected_count>LEVEL_MAX_DISPLACEMENTS || !ed_begin(d))return false;
  for(int i=0;i<d->selected_count;i++){
    LevelBrush *b=ed_brush(d,d->selected[i]);
    LevelDisplacement *grid=level_add_displacement(&d->level,b->id,power);
    if(!grid){ed_cancel(d);return false;}
    int m=1<<power;
    for(int z=0;z<=m;z++)for(int x=0;x<=m;x++){
      float xx=b->min[0]+(b->max[0]-b->min[0])*(float)x/m,zz=b->min[2]+(b->max[2]-b->min[2])*(float)z/m;
      float h=(geo_top(b->min,b->max,b->shape,NULL,xx,zz,NULL)-b->min[1])/(b->max[1]-b->min[1]);
      grid->height[z*LEVEL_DISP_STRIDE+x]=fmaxf(0.000001f,h);
    }
    b->shape=LS_DISPLACEMENT;
  }
  ed_commit(d);return true;
}

/* Regular Catmull-Clark/B-spline refinement of the height component.
 * Interior even samples: [1/8, 3/4, 1/8]; odd samples: [1/2, 1/2].
 * Positions remain a regular XZ grid. Boundary samples are interpolated without
 * smoothing: neighbouring patches keep their common edge instead of cracking. */
static float refined(const LevelDisplacement *old,int x,int z,bool boundary)
{
  int ix=x/2,iz=z/2,m=1<<old->power;
  if(boundary){
    int x1=ix<m?ix+1:ix,z1=iz<m?iz+1:iz;
    float u=(x&1)?0.5f:0,v=(z&1)?0.5f:0;
    return (old->height[iz*LEVEL_DISP_STRIDE+ix]*(1-u)+old->height[iz*LEVEL_DISP_STRIDE+x1]*u)*(1-v)+
           (old->height[z1*LEVEL_DISP_STRIDE+ix]*(1-u)+old->height[z1*LEVEL_DISP_STRIDE+x1]*u)*v;
  }
  int xx[3],zz[3],nx,nz;float wx[3],wz[3];
  if(x&1){nx=2;xx[0]=ix;xx[1]=ix+1;wx[0]=wx[1]=0.5f;}
  else{nx=3;xx[0]=ix-1;xx[1]=ix;xx[2]=ix+1;wx[0]=wx[2]=0.125f;wx[1]=0.75f;}
  if(z&1){nz=2;zz[0]=iz;zz[1]=iz+1;wz[0]=wz[1]=0.5f;}
  else{nz=3;zz[0]=iz-1;zz[1]=iz;zz[2]=iz+1;wz[0]=wz[2]=0.125f;wz[1]=0.75f;}
  float h=0;for(int j=0;j<nz;j++)for(int i=0;i<nx;i++)h+=old->height[zz[j]*LEVEL_DISP_STRIDE+xx[i]]*wx[i]*wz[j];
  return h;
}
bool ed_subdivide(EdDocument *d)
{
  if(!only_brushes(d,1<<LS_DISPLACEMENT))return false;
  for(int i=0;i<d->selected_count;i++){const LevelDisplacement *grid=level_displacement_const(&d->level,d->selected[i]);if(!grid || grid->power>=LEVEL_DISP_MAX_POWER)return false;}
  if(!ed_begin(d))return false;
  for(int i=0;i<d->selected_count;i++){
    LevelDisplacement *grid=level_displacement(&d->level,d->selected[i]),old=*grid;
    grid->power++;int m=1<<grid->power;grid->rows=(1u<<(m+1))-1u;
    memset(grid->height,0,sizeof grid->height);
    for(int z=0;z<=m;z++)for(int x=0;x<=m;x++)grid->height[z*LEVEL_DISP_STRIDE+x]=refined(&old,x,z,x==0||z==0||x==m||z==m);
  }
  ed_commit(d);return true;
}
bool ed_smooth_displacement(EdDocument *d)
{
  if(!only_brushes(d,1<<LS_DISPLACEMENT)||!ed_begin(d))return false;
  for(int i=0;i<d->selected_count;i++){
    LevelDisplacement *grid=level_displacement(&d->level,d->selected[i]),old=*grid;int m=1<<grid->power;
    for(int z=1;z<m;z++)for(int x=1;x<m;x++){
      float h=0;
      for(int j=-1;j<=1;j++)for(int k=-1;k<=1;k++)h+=old.height[(z+j)*LEVEL_DISP_STRIDE+x+k]*(j==0?0.5f:0.25f)*(k==0?0.5f:0.25f);
      grid->height[z*LEVEL_DISP_STRIDE+x]=h;
    }
  }
  ed_commit(d);return true;
}
