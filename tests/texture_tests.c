#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "assets_win.h"
#include "assets.h"
#include "texture_batch.h"

static unsigned good,bad;
static wchar_t root[32768];
#define CHECK(n,t) do { bool yes=(t);printf("%s: %s (line %d)\n",yes?"PASS":"FAIL",n,__LINE__);good+=yes;bad+=!yes; } while(0)
static void path(wchar_t *out,const wchar_t *name) { swprintf(out,32768,L"%ls\\%ls",root,name); }
static bool encode(const wchar_t *w,char *u,unsigned cap) { return WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,w,-1,u,(int)cap,NULL,NULL)!=0; }
static void le32(unsigned char *p,uint32_t n) { for(int k=0;k<4;k++)p[k]=(unsigned char)(n>>(8*k)); }
static bool bmp(const wchar_t *p,unsigned w,unsigned h,bool checker) {
  FILE *f=_wfopen(p,L"wb");if(!f) { char u[131072];encode(p,u,sizeof u);printf("FIXTURE FOPEN: %s; errno %d; Windows %lu\n",u,errno,(unsigned long)GetLastError());return false; }
  unsigned char head[54]={ 'B','M' };le32(head+2,54+w*h*4);le32(head+10,54);le32(head+14,40);
  le32(head+18,w);le32(head+22,(uint32_t)-(int32_t)h);head[26]=1;head[28]=32;le32(head+34,w*h*4);
  bool ok=fwrite(head,1,sizeof head,f)==sizeof head;
  for(unsigned y=0;y<h;y++)for(unsigned x=0;x<w;x++) {
    unsigned char c[4]={77,(unsigned char)(y<h/2?255:0),(unsigned char)(x<w/2?255:0),255};
    if(checker)c[0]=c[1]=c[2]=((x+y)&1)?255:0;
    if(fwrite(c,1,4,f)!=4)ok=false;
  }
  return fclose(f)==0 && ok;
}
static bool equal_file(const wchar_t *a,const wchar_t *b) {
  FILE *x=_wfopen(a,L"rb"),*y=_wfopen(b,L"rb");bool same=x && y;
  if(same)for(;;) { int aa=fgetc(x),bb=fgetc(y);if(aa!=bb){same=false;break;}if(aa==EOF)break; }
  if(x)fclose(x);
  if(y)fclose(y);
  return same;
}
static bool file_bytes(const wchar_t *p,const void *data,size_t n) {
  FILE *f=_wfopen(p,L"wb");if(!f)return false;
  bool ok=fwrite(data,1,n,f)==n;return fclose(f)==0 && ok;
}
static bool exists(const wchar_t *p) { return GetFileAttributesW(p)!=INVALID_FILE_ATTRIBUTES; }
static void remove_own_tree(const wchar_t *dir) {
  wchar_t pattern[32768];swprintf(pattern,32768,L"%ls\\*",dir);WIN32_FIND_DATAW d;HANDLE h=FindFirstFileW(pattern,&d);
  if(h!=INVALID_HANDLE_VALUE) {
    do { if(!wcscmp(d.cFileName,L".") || !wcscmp(d.cFileName,L".."))continue;
      wchar_t p[32768];if(wcslen(dir)+wcslen(d.cFileName)+2>=32768)continue;swprintf(p,32768,L"%ls\\%ls",dir,d.cFileName);
      if((d.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) && !(d.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))remove_own_tree(p);
      else DeleteFileW(p);
    }while(FindNextFileW(h,&d));FindClose(h);
  }
  RemoveDirectoryW(dir);
}
static void conversion(void) {
  wchar_t src[32768],out[32768],copy[32768];char m[512],u[131072];uint32_t *px=NULL;
  path(src,L"source.bmp");path(out,L"source.ptx");path(copy,L"source-backup.bmp");
  CHECK("BMP fixture created",bmp(src,128,128,false) && CopyFileW(src,copy,TRUE));
  CHECK("single image -> opaque PTX",ew_convert_texture(src,out,true,m,sizeof m)==1);
  encode(out,u,sizeof u);CHECK("runtime reader accepts converter PTX",asset_image_read(u,64,64,&px,m,sizeof m));
  if(px){CHECK("red/green channels and top-first rows preserved",px[0]==0xffffff4du && px[63]==0xff00ff4du && px[63*64]==0xffff004du);free(px);px=NULL;}
  CHECK("source bytes unchanged",equal_file(src,copy));
  CHECK("identical existing output reused",ew_convert_texture(src,out,true,m,sizeof m)==2);
  path(out,L"protected.ptx");const char sentinel[]="USER FILE: DO NOT REPLACE";file_bytes(out,sentinel,sizeof sentinel);
  CHECK("different existing output refused",ew_convert_texture(src,out,false,m,sizeof m)==0 && strstr(m,"exists"));
  FILE *f=_wfopen(out,L"rb");char b[128]={0};if(f){fread(b,1,sizeof b,f);fclose(f);}
  CHECK("refusal preserves target bytes",!memcmp(b,sentinel,sizeof sentinel));
  path(out,L"not-a-texture.png");CHECK("wrong output extension rejected",ew_convert_texture(src,out,false,m,sizeof m)==0 && !exists(out));
  path(out,L"absent\\new.ptx");CHECK("missing output parent is an error, no partial target",ew_convert_texture(src,out,false,m,sizeof m)==0 && !exists(out));
  path(src,L"missing.png");path(out,L"missing.ptx");CHECK("missing input reported",ew_convert_texture(src,out,false,m,sizeof m)==0 && *m && !exists(out));
  path(src,L"corrupt.png");file_bytes(src,"not an image",12);CHECK("bad WIC file reported",ew_convert_texture(src,out,false,m,sizeof m)==0 && *m && !exists(out));
  path(src,L"checker.bmp");bmp(src,128,128,true);uint32_t *nn=NULL,*area=NULL;
  bool ok=ew_texture_preview(src,true,&nn,m,sizeof m) && ew_texture_preview(src,false,&area,m,sizeof m);
  CHECK("both resizing modes decode",ok);
  CHECK("nearest and area previews are genuinely different",ok && memcmp(nn,area,64*64*4));free(nn);free(area);
  path(src,L"source.bmp");path(out,L"source.ptx");uint32_t *preview=NULL,*written=NULL;
  bool read=ew_texture_preview(src,true,&preview,m,sizeof m) && encode(out,u,sizeof u) && asset_image_read(u,64,64,&written,m,sizeof m);
  CHECK("preview pixels match written PTX exactly",read && !memcmp(preview,written,64*64*4));free(preview);free(written);
}
static void prepared(void) {
  wchar_t src[32768],out[32768],map[32768],resolved[32768];char m[512],u[131072],relative[LEVEL_ASSET_PATH],name[LEVEL_NAME_SIZE];
  path(src,L"source.ptx");path(out,L"prepared.ptx");CopyFileW(src,out,TRUE);
  FILE *f=_wfopen(out,L"r+b");if(f){fseek(f,11,SEEK_SET);fputc(42,f);fclose(f);} /* Alpha is ignored by runtime but must survive copy. */
  path(map,L"\u043a\u0430\u0440\u0442\u0430.pmap");
  bool imported=ew_import_path(NULL,map,out,false,relative,name,m,sizeof m);
  char map_u[131072],target_u[131072];encode(map,map_u,sizeof map_u);
  bool located=imported && level_asset_resolve(map_u,relative,target_u,sizeof target_u) && MultiByteToWideChar(CP_UTF8,0,target_u,-1,resolved,32768);
  CHECK("prepared PTX registers map-relative dependency",located && !strncmp(relative,"assets/",7));
  CHECK("editor import copies PTX byte-for-byte, no re-encoding",located && equal_file(out,resolved));
  uint32_t *thumb=NULL;CHECK("PTX folder thumbnail decoded",ew_thumbnail(out,80,&thumb,m,sizeof m));free(thumb);
  CHECK("unsupported thumbnail size rejected",!ew_thumbnail(out,257,&thumb,m,sizeof m));
  path(src,L"bad.ptx");file_bytes(src,"PTX1\x40\0\x40\0",8);path(out,L"bad-out.ptx");
  CHECK("truncated PTX rejected",ew_convert_texture(src,out,false,m,sizeof m)==0 && !exists(out));
  CHECK("editor also rejects truncated PTX",!ew_import_path(NULL,map,src,false,relative,name,m,sizeof m));
  file_bytes(src,"PTX1\x80\0\x40\0",8);
  CHECK("wrong PTX dimensions not resized silently",ew_convert_texture(src,out,false,m,sizeof m)==0 && strstr(m,"64x64"));
  file_bytes(src,"XXXX\x40\0\x40\0",8);CHECK("wrong PTX magic rejected",!ew_texture_preview(src,false,&thumb,m,sizeof m));
  path(src,L"source.ptx");path(out,L"oversize.ptx");CopyFileW(src,out,TRUE);f=_wfopen(out,L"ab");if(f){fputc(0,f);fclose(f);}
  CHECK("oversized PTX rejected",!ew_texture_preview(out,false,&thumb,m,sizeof m));
  uint32_t *sky=malloc(ASSET_SKY_W*ASSET_SKY_H*4);
  if(sky)for(unsigned i=0;i<ASSET_SKY_W*ASSET_SKY_H;i++)sky[i]=0xff123456;
  path(src,L"sky.ptx");encode(src,u,sizeof u);bool made=sky && asset_image_write(u,ASSET_SKY_W,ASSET_SKY_H,sky,m,sizeof m);free(sky);
  CHECK("sky PTX fixture",made);
  CHECK("world converter refuses sky PTX",made && !ew_texture_preview(src,false,&thumb,m,sizeof m));
  CHECK("world editor import refuses sky dimensions",!ew_import_path(NULL,map,src,false,relative,name,m,sizeof m));
  CHECK("prepared sky can be copied through sky importer",ew_import_path(NULL,map,src,true,relative,name,m,sizeof m));
}
static void batches(void) {
  wchar_t in[32768],nested[32768],file[32768],output[32768];char m[512];
  path(in,L"input");CreateDirectoryW(in,NULL);path(nested,L"input\\nested");CHECK("nested fixture directory",CreateDirectoryW(nested,NULL)!=0);
  path(file,L"input\\a.bmp");bmp(file,8,8,false);path(file,L"input\\b.BMP");bmp(file,8,8,true);
  path(file,L"input\\broken.jpg");file_bytes(file,"broken",6);path(file,L"input\\ignored.txt");file_bytes(file,"text",4);
  path(file,L"input\\nested\\\u0442\u0435\u043a\u0441\u0442.bmp");CHECK("nested Unicode BMP fixture",bmp(file,8,8,false));
  TbQueue q={0};CHECK("nonrecursive folder queue",tb_add_folder(&q,in,false,m,sizeof m) && q.count==3 && q.skipped==1);
  bool recursive=tb_add_folder(&q,in,true,m,sizeof m);
  if(!recursive || q.count!=4)printf("SCAN DIAGNOSTIC: count=%u errors=%u skipped=%u message=%s\n",q.count,q.scan_errors,q.skipped,m);
  CHECK("recursive queue adds nested Unicode file",recursive && q.count==4);
  path(file,L"input\\a.bmp");CHECK("duplicate source is not added twice",tb_add_file(&q,file,NULL,m,sizeof m) && q.count==4);
  path(file,L"checker.bmp");CHECK("relative traversal rejected",!tb_add_file(&q,file,L"..\\outside.bmp",m,sizeof m) && q.count==4);
  path(file,L"input\\a.bmp");CHECK("supported mixed case extension and unsupported rejection",tb_supported(L"image.PTX") && !tb_supported(L"image.txt") && !tb_supported(NULL));
  path(output,L"output");CHECK("output root prepared",tb_targets(&q,output,m,sizeof m));
  unsigned written=0,errors=0;
  for(unsigned i=0;i<q.count;i++) { TbItem *it=&q.items[i];int r=tb_convert_item(it,false,it->message,sizeof it->message);it->state=r?TB_WRITTEN:TB_FAILED;written+=r==1;errors+=!r; }
  CHECK("batch continues after per-file decode error",written==3 && errors==1);
  path(file,L"output\\nested\\\u0442\u0435\u043a\u0441\u0442.ptx");CHECK("recursive relative subfolders preserved",exists(file));
  unsigned reused=0;for(unsigned i=0;i<q.count;i++){TbItem *it=&q.items[i];int r=tb_convert_item(it,false,m,sizeof m);reused+=r==2;}
  CHECK("repeat batch reuses all good outputs",reused==3);
  wchar_t report1[32768],report2[32768];
  CHECK("automatic UTF-8 CSV report saved",tb_report(&q,output,report1,32768,m,sizeof m));
  CHECK("second report uses unique filename",tb_report(&q,output,report2,32768,m,sizeof m) && _wcsicmp(report1,report2));
  FILE *f=_wfopen(report1,L"rb");char content[20000]={0};if(f){fread(content,1,sizeof content-1,f);fclose(f);}
  CHECK("report has BOM, successes, error and Unicode",!memcmp(content,"\xef\xbb\xbf",3) && strstr(content,"Written") && strstr(content,"ERROR") && strstr(content,"\xd1\x82\xd0\xb5\xd0\xba\xd1\x81\xd1\x82"));
  CHECK("prior report not changed",equal_file(report1,report2));
  snprintf(q.items[0].message,sizeof q.items[0].message,"=DANGEROUS(\"formula\")");
  CHECK("formula-safe report generated",tb_report(&q,output,report2,32768,m,sizeof m));
  f=_wfopen(report2,L"rb");memset(content,0,sizeof content);if(f){fread(content,1,sizeof content-1,f);fclose(f);}
  CHECK("CSV escapes quotes and spreadsheet formulas",strstr(content,"\"'=DANGEROUS(\"\"formula\"\")\""));
  TbQueue collision={0};path(file,L"source.bmp");tb_add_file(&collision,file,L"same.bmp",m,sizeof m);
  path(file,L"checker.bmp");tb_add_file(&collision,file,L"same.png",m,sizeof m);tb_targets(&collision,output,m,sizeof m);
  CHECK("different basename collision is explicit, not replacement",tb_convert_item(&collision.items[0],true,m,sizeof m)==1 && tb_convert_item(&collision.items[1],true,m,sizeof m)==0 && strstr(m,"exists"));
  tb_free(&collision);tb_free(&q);
  CHECK("free resets queue ownership",q.items==NULL && q.count==0 && q.capacity==0);
}
int main(void) {
  HRESULT hr=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);if(FAILED(hr))return 2;
  wchar_t temp[32768];GetTempPathW(32768,temp);swprintf(root,32768,L"%lspanelka-texture-tests-%lu-%llu",temp,(unsigned long)GetCurrentProcessId(),(unsigned long long)GetTickCount64());
  if(!CreateDirectoryW(root,NULL)){CoUninitialize();return 2;}
  conversion();prepared();batches();
  printf("TEXTURES: %u passed, %u failed\n",good,bad);remove_own_tree(root);CoUninitialize();return bad?1:0;
}
