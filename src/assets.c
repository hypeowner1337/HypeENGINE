#include "assets.h"
#include "world.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

struct AssetSet {
  uint32_t *tiles[LEVEL_MAX_TEXTURES], *sky;
  float yaw;
};
static uint32_t *sky_pixels;
static float sky_yaw;

static bool error(char *m,unsigned cap,const char *fmt,...)
{
  if(cap){va_list ap;va_start(ap,fmt);vsnprintf(m,cap,fmt,ap);va_end(ap);}return false;
}
bool asset_image_read(const char *path,unsigned w,unsigned h,uint32_t **out,char *m,unsigned cap)
{
  if(!out || w==0 || h==0 || w>ASSET_SKY_W || h>ASSET_SKY_H)return error(m,cap,"invalid PTX dimensions");
  *out=NULL;FILE *f=level_open_utf8(path,false);
  if(!f)return error(m,cap,"cannot open asset: %.180s",path);
  unsigned char header[8];
  if(fread(header,1,8,f)!=8 || memcmp(header,"PTX1",4) ||
     ((unsigned)header[4]|(unsigned)header[5]<<8)!=w || ((unsigned)header[6]|(unsigned)header[7]<<8)!=h){
    fclose(f);return error(m,cap,"asset must be PTX1 %ux%u: %.160s",w,h,path);
  }
  uint32_t *p=malloc((size_t)w*h*sizeof *p);
  if(!p){fclose(f);return error(m,cap,"out of memory loading asset");}
  unsigned char row[ASSET_SKY_W*4];bool ok=true;
  for(unsigned y=0;y<h&&ok;y++){
    if(fread(row,4,w,f)!=w){ok=false;break;}
    for(unsigned x=0;x<w;x++)p[y*w+x]=0xff000000u|(uint32_t)row[4*x]<<16|(uint32_t)row[4*x+1]<<8|row[4*x+2];
  }
  if(fgetc(f)!=EOF || ferror(f))ok=false;
  fclose(f);
  if(!ok){free(p);return error(m,cap,"truncated/oversized asset: %.180s",path);}
  *out=p;return true;
}
bool asset_image_write(const char *path,unsigned w,unsigned h,const uint32_t *p,char *m,unsigned cap)
{
  if(!p || w==0 || h==0 || w>ASSET_SKY_W || h>ASSET_SKY_H)return error(m,cap,"invalid PTX dimensions");
  FILE *f=level_open_utf8(path,true);if(!f)return error(m,cap,"cannot create asset: %.180s",path);
  unsigned char header[8]={'P','T','X','1',(unsigned char)w,(unsigned char)(w>>8),(unsigned char)h,(unsigned char)(h>>8)};
  bool ok=fwrite(header,1,8,f)==8;unsigned char row[ASSET_SKY_W*4];
  for(unsigned y=0;y<h&&ok;y++){
    for(unsigned x=0;x<w;x++){uint32_t c=p[y*w+x];row[4*x]=(unsigned char)(c>>16);row[4*x+1]=(unsigned char)(c>>8);row[4*x+2]=(unsigned char)c;row[4*x+3]=255;}
    ok=fwrite(row,4,w,f)==w;
  }
  if(fclose(f))ok=false;
  return ok || error(m,cap,"failed writing asset: %.180s",path);
}
void assets_discard(AssetSet *s)
{
  if(!s)return;
  for(int i=0;i<LEVEL_MAX_TEXTURES;i++)free(s->tiles[i]);
  free(s->sky);free(s);
}
bool assets_prepare(const Level *l,const char *map,AssetSet **out,char *m,unsigned cap)
{
  *out=NULL;AssetSet *s=calloc(1,sizeof *s);if(!s)return error(m,cap,"out of memory preparing assets");
  char path[2048];
  for(int i=0;i<l->texture_count;i++){
    const LevelTexture *t=&l->textures[i];int slot=(int)t->material-LEVEL_TEXTURE_FIRST;
    if(slot<0 || slot>=LEVEL_MAX_TEXTURES || s->tiles[slot] || !level_asset_resolve(map,t->path,path,sizeof path)){
      assets_discard(s);return error(m,cap,"invalid texture asset path/slot");
    }
    if(!asset_image_read(path,ASSET_TILE_SIZE,ASSET_TILE_SIZE,&s->tiles[slot],m,cap)){assets_discard(s);return false;}
  }
  if(l->sky[0]){
    if(!level_asset_resolve(map,l->sky,path,sizeof path)){assets_discard(s);return error(m,cap,"invalid sky asset path");}
    if(!asset_image_read(path,ASSET_SKY_W,ASSET_SKY_H,&s->sky,m,cap)){assets_discard(s);return false;}
  }
  s->yaw=l->sky_yaw;*out=s;return true;
}
void assets_commit(AssetSet *s)
{
  atlas_paint();
  for(int i=0;i<LEVEL_MAX_TEXTURES;i++)if(s->tiles[i]){
    int x,y,w,h;atlas_rect(LEVEL_TEXTURE_FIRST+i,&x,&y,&w,&h);
    for(int z=0;z<h;z++)memcpy(&atlas_px[(y+z)*GAME_ATLAS_SIZE+x],s->tiles[i]+z*w,(size_t)w*sizeof(uint32_t));
  }
  free(sky_pixels);sky_pixels=s->sky;sky_yaw=s->yaw;s->sky=NULL;assets_discard(s);
}
void assets_reset(void)
{
  free(sky_pixels);sky_pixels=NULL;sky_yaw=0;atlas_paint();
}
const uint32_t *game_sky_pixels(void){return sky_pixels;}
float assets_sky_yaw(void){return sky_yaw;}
