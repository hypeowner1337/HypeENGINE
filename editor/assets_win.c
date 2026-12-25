#define COBJMACROS
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <wincodec.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <math.h>
#include "assets_win.h"
#include "assets.h"

static bool err(char *m,unsigned cap,const char *text)
{
  if(cap)snprintf(m,cap,"%s (Windows %lu)",text,(unsigned long)GetLastError());
  return false;
}
static bool utf8(const wchar_t *w,char *s,int cap)
{
  return WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w,-1,s,cap,NULL,NULL)!=0;
}
static bool wide(const char *s,wchar_t *w,int cap)
{
  return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,w,cap)!=0;
}
static bool parent_dir(const wchar_t *map,wchar_t *out,size_t cap)
{
  if(wcslen(map)>=cap)return false;
  wcscpy(out,map);
  wchar_t *last=NULL;for(wchar_t *s=out;*s;s++)if(*s=='/'||*s=='\\')last=s;
  if(last)*(last+1)=0;else wcscpy(out,L".\\");return true;
}
static bool is_ptx(const wchar_t *p) {
  const wchar_t *e=p?wcsrchr(p,L'.'):NULL; return e && !_wcsicmp(e,L".ptx");
}
static bool read_ptx(const wchar_t *path,unsigned *w,unsigned *h,uint32_t **out,char *m,unsigned cap) {
  *out=NULL;
  FILE *f=_wfopen(path,L"rb"); unsigned char b[8];
  bool valid=f && fread(b,1,8,f)==8 && !memcmp(b,"PTX1",4);
  if(f)fclose(f);
  if(!valid){if(cap)snprintf(m,cap,"Invalid PTX1 header");return false;}
  *w=(unsigned)b[4]|(unsigned)b[5]<<8; *h=(unsigned)b[6]|(unsigned)b[7]<<8;
  if(!((*w==ASSET_TILE_SIZE && *h==ASSET_TILE_SIZE)||(*w==ASSET_SKY_W && *h==ASSET_SKY_H))) {
    if(cap)snprintf(m,cap,"PTX must be 64x64 world texture or 1024x512 sky");
    return false;
  }
  char u[131072];
  if(!utf8(path,u,sizeof u))return err(m,cap,"PTX path cannot be encoded as UTF-8");
  return asset_image_read(u,*w,*h,out,m,cap);
}
/* WIC decodes; this bounded, row-streamed resizer is deterministic on native
 * Windows and Wine (some WIC substitutes ignore the requested interpolation).
 * It keeps at most one source row, one output row of sums, and the final image.
 * Area filtering is a box integral, not a mipmap, RGB555 or alpha conversion. */
static HRESULT resize_rgba(IWICFormatConverter *source,unsigned sw,unsigned sh,
                           unsigned w,unsigned h,bool nearest,uint32_t **out) {
  *out=NULL;
  unsigned char *row=malloc((size_t)sw*4);
  double *sum=nearest?NULL:calloc((size_t)w*3,sizeof *sum);
  uint32_t *pixels=malloc((size_t)w*h*sizeof *pixels);
  if(!row || (!nearest && !sum) || !pixels){free(row);free(sum);free(pixels);return E_OUTOFMEMORY;}
  HRESULT hr=S_OK;double xs=(double)sw/w,ys=(double)sh/h;
  for(unsigned y=0;y<h && SUCCEEDED(hr);y++) {
    if(nearest) {
      unsigned sy=(unsigned)(((uint64_t)y*2+1)*sh/(2*h));if(sy>=sh)sy=sh-1;
      WICRect r={0,(INT)sy,(INT)sw,1};
      hr=IWICFormatConverter_CopyPixels(source,&r,sw*4,sw*4,row);
      if(FAILED(hr))break;
      for(unsigned x=0;x<w;x++) {
        unsigned sx=(unsigned)(((uint64_t)x*2+1)*sw/(2*w));if(sx>=sw)sx=sw-1;
        const unsigned char *c=row+sx*4;
        pixels[y*w+x]=0xff000000u|(uint32_t)c[0]<<16|(uint32_t)c[1]<<8|c[2];
      }
      continue;
    }
    memset(sum,0,(size_t)w*3*sizeof *sum);
    double y0=y*ys,y1=(y+1)*ys;
    unsigned first=(unsigned)floor(y0),end=(unsigned)ceil(y1);if(end>sh)end=sh;
    for(unsigned sy=first;sy<end && SUCCEEDED(hr);sy++) {
      WICRect r={0,(INT)sy,(INT)sw,1};
      hr=IWICFormatConverter_CopyPixels(source,&r,sw*4,sw*4,row);if(FAILED(hr))break;
      double wy=fmin(y1,sy+1.0)-fmax(y0,(double)sy);
      for(unsigned x=0;x<w;x++) {
        double x0=x*xs,x1=(x+1)*xs;
        unsigned left=(unsigned)floor(x0),right=(unsigned)ceil(x1);if(right>sw)right=sw;
        for(unsigned sx=left;sx<right;sx++) {
          double weight=wy*(fmin(x1,sx+1.0)-fmax(x0,(double)sx));
          for(int k=0;k<3;k++)sum[3*x+k]+=row[4*sx+k]*weight;
        }
      }
    }
    for(unsigned x=0;x<w;x++) {
      uint32_t c[3];for(int k=0;k<3;k++)c[k]=(uint32_t)fmin(255.0,fmax(0.0,floor(sum[3*x+k]/(xs*ys)+.5)));
      pixels[y*w+x]=0xff000000u|c[0]<<16|c[1]<<8|c[2];
    }
  }
  free(row);free(sum);
  if(FAILED(hr)){free(pixels);return hr;}
  *out=pixels;return S_OK;
}
static bool decode_mode(const wchar_t *path,unsigned w,unsigned h,uint32_t **out,bool nearest,char *m,unsigned cap)
{
  if(is_ptx(path)) {
    unsigned sw,sh;uint32_t *original=NULL;
    if(!read_ptx(path,&sw,&sh,&original,m,cap))return false;
    *out=malloc((size_t)w*h*sizeof **out);
    if(!*out){free(original);return err(m,cap,"Out of memory");}
    for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++)(*out)[y*w+x]=original[(y*sh/h)*sw+x*sw/w];
    free(original);return true;
  }
  IWICImagingFactory *factory=NULL;IWICBitmapDecoder *decoder=NULL;IWICBitmapFrameDecode *frame=NULL;
  IWICFormatConverter *converter=NULL;
  HRESULT hr=CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void **)&factory);
  if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateDecoderFromFilename(factory,path,NULL,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder);
  if(SUCCEEDED(hr))hr=IWICBitmapDecoder_GetFrame(decoder,0,&frame);
  UINT sw=0,sh=0;
  if(SUCCEEDED(hr))hr=IWICBitmapFrameDecode_GetSize(frame,&sw,&sh);
  /* Reject decompression bombs before asking WIC to resize them. */
  if(SUCCEEDED(hr) && (!sw || !sh || sw>16384 || sh>16384 || (uint64_t)sw*sh>67108864u))hr=E_INVALIDARG;
  if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateFormatConverter(factory,&converter);
  if(SUCCEEDED(hr))hr=IWICFormatConverter_Initialize(converter,(IWICBitmapSource *)frame,&GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom);
  uint32_t *pixels=NULL;
  if(SUCCEEDED(hr))hr=resize_rgba(converter,sw,sh,w,h,nearest,&pixels);
  if(converter)IWICFormatConverter_Release(converter);
  if(frame)IWICBitmapFrameDecode_Release(frame);
  if(decoder)IWICBitmapDecoder_Release(decoder);
  if(factory)IWICImagingFactory_Release(factory);
  if(FAILED(hr)){free(pixels);if(cap)snprintf(m,cap,"Windows image decoder failed (HRESULT %08lx). Use PNG/JPEG/BMP, up to 64 megapixels.",(unsigned long)hr);return false;}
  *out=pixels;return true;
}
bool ew_import_image(HWND owner,const wchar_t *map,bool sky,char relative[LEVEL_ASSET_PATH],char name[LEVEL_NAME_SIZE],char *m,unsigned cap)
{
  if(cap)m[0]=0;
  if(!map[0])return err(m,cap,"Save the map before importing assets");
  wchar_t path[32768]=L"";OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=owner;
  of.lpstrFilter=L"Images / ready PTX (PNG/JPEG/BMP/TIFF/GIF/PTX)\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.gif;*.ptx\0All files\0*.*\0";
  of.lpstrTitle=sky?L"Import sky: 2:1 panorama or prepared 1024 x 512 PTX":L"Import image or prepared 64 x 64 PTX (opaque world texture)";
  of.lpstrFile=path;of.nMaxFile=32768;of.Flags=OFN_EXPLORER|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  if(!GetOpenFileNameW(&of))return false;
  return ew_import_path(owner, map, path, sky, relative, name, m, cap);
}
bool ew_thumbnail(const wchar_t *path, unsigned size, uint32_t **pixels, char *m, unsigned cap) {
  if (!pixels || !path || !size || size > 256)
    return false;
  *pixels=NULL;
  return decode_mode(path, size, size, pixels, false, m, cap);
}
bool ew_import_path(HWND owner, const wchar_t *map, const wchar_t *path, bool sky,
                    char relative[LEVEL_ASSET_PATH], char name[LEVEL_NAME_SIZE], char *m, unsigned cap) {
  if (cap)
    m[0] = 0;
  if (!map[0])
    return err(m, cap, "Save the map before importing assets");
  uint32_t *pixels=NULL;unsigned w=sky?ASSET_SKY_W:ASSET_TILE_SIZE,h=sky?ASSET_SKY_H:ASSET_TILE_SIZE;
  if(is_ptx(path)) {
    unsigned pw,ph;
    if(!read_ptx(path,&pw,&ph,&pixels,m,cap))return false;
    if(pw!=w || ph!=h){free(pixels);if(cap)snprintf(m,cap,"Wrong PTX dimensions for this asset type");return false;}
  } else if(!decode_mode(path,w,h,&pixels,false,m,cap))return false;
  const wchar_t *base=path;for(const wchar_t *s=path;*s;s++)if(*s=='/'||*s=='\\')base=s+1;
  char source_name[1024];
  if(!utf8(base,source_name,sizeof source_name))strcpy(source_name,"Imported image");
  char *ext=strrchr(source_name,'.');if(ext)*ext=0;
  size_t len=strlen(source_name);if(len>=LEVEL_NAME_SIZE){len=LEVEL_NAME_SIZE-1;while(len && ((unsigned char)source_name[len]&0xc0)==0x80)len--;}
  memcpy(name,source_name,len);name[len]=0;
  wchar_t dir[32768],temp[32768],target[32768];
  if(!parent_dir(map,dir,32768)||wcslen(dir)+8>=32768){free(pixels);return err(m,cap,"Asset path too long");}
  wcscat(dir,L"assets");int result=SHCreateDirectoryExW(owner,dir,NULL);
  if(result!=ERROR_SUCCESS && result!=ERROR_ALREADY_EXISTS && result!=ERROR_FILE_EXISTS){free(pixels);SetLastError((DWORD)result);return err(m,cap,"Cannot create assets directory");}
  bool owned=false;
  for(int i=0;i<16;i++){
    if(!GetTempFileNameW(dir,sky?L"sky":L"tex",0,temp))break;
    if(wcslen(temp)+5>=32768){DeleteFileW(temp);break;}
    wcscpy(target,temp);wcscat(target,L".ptx");
    if(GetFileAttributesW(target)==INVALID_FILE_ATTRIBUTES){owned=true;break;}
    DeleteFileW(temp);
  }
  if(!owned){free(pixels);return err(m,cap,"Cannot reserve a unique asset filename");}
  char encoded[131072];
  bool ok=is_ptx(path)?CopyFileW(path,temp,FALSE)!=0:
    utf8(temp,encoded,sizeof encoded)&&asset_image_write(encoded,w,h,pixels,m,cap);
  if(!ok && is_ptx(path))err(m,cap,"Cannot copy prepared PTX");
  free(pixels);
  /* Validate the copied snapshot too, in case the source changed meanwhile. */
  if(ok && is_ptx(path)) {
    uint32_t *check=NULL;
    ok=utf8(temp,encoded,sizeof encoded) && asset_image_read(encoded,w,h,&check,m,cap);
    free(check);
  }
  if(ok && !MoveFileW(temp,target)){err(m,cap,"Cannot finish asset import");ok=false;}
  if(!ok){DeleteFileW(temp);return false;}
  base=wcsrchr(target,L'\\');if(!base)base=wcsrchr(target,L'/');base=base?base+1:target;
  char file[128];
  if(!utf8(base,file,sizeof file)){DeleteFileW(target);return err(m,cap,"Asset filename conversion failed");}
  snprintf(relative,LEVEL_ASSET_PATH,"assets/%s",file);return true;
}
static bool identical(const wchar_t *a,const wchar_t *b)
{
  FILE *x=_wfopen(a,L"rb"),*y=_wfopen(b,L"rb");if(!x||!y){if(x)fclose(x);if(y)fclose(y);return false;}
  bool same=true;unsigned char aa[4096],bb[4096];
  for(;;){size_t na=fread(aa,1,sizeof aa,x),nb=fread(bb,1,sizeof bb,y);if(na!=nb||memcmp(aa,bb,na)){same=false;break;}if(!na)break;}
  if(ferror(x)||ferror(y))same=false;
  fclose(x);fclose(y);return same;
}
static bool copy_asset(const wchar_t *from,const wchar_t *to,const char *relative,char *m,unsigned cap)
{
  char source_map[131072],target_map[131072],a[131072],b[131072];
  if(!utf8(from,source_map,sizeof source_map)||!utf8(to,target_map,sizeof target_map)||
     !level_asset_resolve(source_map,relative,a,sizeof a)||!level_asset_resolve(target_map,relative,b,sizeof b))return err(m,cap,"Asset path conversion failed");
  wchar_t wa[32768],wb[32768],dir[32768];
  if(!wide(a,wa,32768)||!wide(b,wb,32768))return err(m,cap,"Asset path too long");
  if(!_wcsicmp(wa,wb))return true;
  if(!parent_dir(wb,dir,32768))return false;
  int made=SHCreateDirectoryExW(NULL,dir,NULL);
  if(made!=ERROR_SUCCESS&&made!=ERROR_ALREADY_EXISTS&&made!=ERROR_FILE_EXISTS)return err(m,cap,"Cannot create destination asset directory");
  if(CopyFileW(wa,wb,TRUE))return true;
  if(GetLastError()==ERROR_FILE_EXISTS && identical(wa,wb))return true;
  if(cap)snprintf(m,cap,"Cannot copy %.170s: missing source or a DIFFERENT asset already exists at the destination. Nothing was overwritten.",relative);
  return false;
}
bool ew_copy_assets(const Level *l,const wchar_t *from,const wchar_t *to,char *m,unsigned cap)
{
  for(int i=0;i<l->texture_count;i++)if(!copy_asset(from,to,l->textures[i].path,m,cap))return false;
  return !l->sky[0] || copy_asset(from,to,l->sky,m,cap);
}

bool ew_texture_preview(const wchar_t *source,bool nearest,uint32_t **pixels,char *m,unsigned cap) {
  if(cap)m[0]=0;
  if(!pixels || !source || !*source){if(cap)snprintf(m,cap,"Choose a source image");return false;}
  *pixels=NULL;
  if(is_ptx(source)) {
    unsigned w,h;
    if(!read_ptx(source,&w,&h,pixels,m,cap))return false;
    if(w!=ASSET_TILE_SIZE || h!=ASSET_TILE_SIZE){free(*pixels);*pixels=NULL;if(cap)snprintf(m,cap,"World textures must be 64x64, not sky");return false;}
    return true;
  }
  return decode_mode(source,ASSET_TILE_SIZE,ASSET_TILE_SIZE,pixels,nearest,m,cap);
}
int ew_convert_texture(const wchar_t *source,const wchar_t *target,bool nearest,char *m,unsigned cap) {
  if(cap)m[0]=0;
  const wchar_t *ext=target?wcsrchr(target,L'.'):NULL;
  if(!ext || _wcsicmp(ext,L".ptx")){if(cap)snprintf(m,cap,"Output filename must end in .ptx");return 0;}
  uint32_t *pixels=NULL;
  if(!ew_texture_preview(source,nearest,&pixels,m,cap))return 0;
  wchar_t dir[32768],temp[32768];char u[131072];
  if(!parent_dir(target,dir,32768) || !GetTempFileNameW(dir,L"ptx",0,temp)){
    free(pixels);err(m,cap,"Cannot reserve a temporary file in output folder");return 0;
  }
  bool ok=utf8(temp,u,sizeof u)&&asset_image_write(u,ASSET_TILE_SIZE,ASSET_TILE_SIZE,pixels,m,cap);
  free(pixels);
  int result=0;bool moved=false;
  if(ok) {
    if(GetFileAttributesW(target)!=INVALID_FILE_ATTRIBUTES) {
      if(identical(temp,target)){result=2;if(cap)snprintf(m,cap,"Identical PTX already exists (reused)");}
      else if(cap)snprintf(m,cap,"Different output already exists; nothing overwritten");
    } else if(MoveFileW(temp,target)) {result=1;moved=true;if(cap)snprintf(m,cap,"Converted: 64x64 opaque PTX1");}
    else err(m,cap,"Cannot publish PTX (target may have appeared); nothing overwritten");
  }
  if(!moved)DeleteFileW(temp); /* Only the temporary file reserved by this call. */
  return result;
}
