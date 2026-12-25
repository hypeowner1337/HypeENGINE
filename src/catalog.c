#include "catalog.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static bool map_extension(const char *s)
{
  size_t n=strlen(s);if(n<6)return false;
  const char *e=s+n-5;
  return e[0]=='.'&&(e[1]=='p'||e[1]=='P')&&(e[2]=='m'||e[2]=='M')&&(e[3]=='a'||e[3]=='A')&&(e[4]=='p'||e[4]=='P');
}
static void add(LevelCatalog *c,const char *dir,const char *file)
{
  if(!map_extension(file) || strchr(file,'/') || strchr(file,'\\') || strchr(file,':'))return;
  size_t n=strlen(file),d=strlen(dir);
  if(n>=LEVEL_NAME_SIZE || n+d+2>=CATALOG_PATH)return;
  int slot=c->count;
  if(c->count==CATALOG_MAX_MAPS){
    /* Keep the same lexicographically first maps even when enumeration order
     * differs (FAT/POSIX/Win32) and the fixed console catalogue is full. */
    slot=1;
    for(int i=2;i<c->count;i++)if(strcmp(c->maps[i].name,c->maps[slot].name)>0)slot=i;
    char name[LEVEL_NAME_SIZE];memcpy(name,file,n+1);name[n-5]=0;
    if(strcmp(name,c->maps[slot].name)>=0)return;
  } else c->count++;
  CatalogMap *m=&c->maps[slot];
  memcpy(m->name,file,n+1);m->name[n-5]=0;
  snprintf(m->path,sizeof m->path,"%s/%s",dir,file);
}
static int compare(const void *a,const void *b)
{
  return strcmp(((const CatalogMap *)a)->name,((const CatalogMap *)b)->name);
}
bool catalog_scan(LevelCatalog *c,const char *dir)
{
  memset(c,0,sizeof *c);c->count=1;
  strcpy(c->maps[0].name,"Встроенная кампания (резерв)");
#ifdef _WIN32
  wchar_t wide[32768],pattern[32768];
  if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,dir,-1,wide,32768)||wcslen(wide)+3>=32768)return false;
  wcscpy(pattern,wide);wcscat(pattern,L"\\*");WIN32_FIND_DATAW data;
  HANDLE h=FindFirstFileW(pattern,&data);if(h==INVALID_HANDLE_VALUE)return false;
  do{
    if(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)continue;
    char file[256];
    if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,data.cFileName,-1,file,sizeof file,NULL,NULL))add(c,dir,file);
  }while(FindNextFileW(h,&data));
  FindClose(h);
#else
  DIR *directory=opendir(dir);if(!directory)return false;
  struct dirent *entry;
  while((entry=readdir(directory))!=NULL){
    if(!map_extension(entry->d_name))continue;
    char path[CATALOG_PATH];int n=snprintf(path,sizeof path,"%s/%s",dir,entry->d_name);
    if(n<0 || (unsigned)n>=sizeof path)continue;
    struct stat st;if(stat(path,&st) || !S_ISREG(st.st_mode))continue;
    add(c,dir,entry->d_name);
  }
  closedir(directory);
#endif
  qsort(c->maps+1,(size_t)(c->count-1),sizeof c->maps[0],compare);return true;
}
