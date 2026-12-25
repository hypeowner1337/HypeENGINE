/* QA-only native control driver, built separately, never in release targets. */
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include <string.h>
#include "commands.h"
static HWND first_edit;
static BOOL CALLBACK find_edit(HWND h,LPARAM p) {
  (void)p;wchar_t c[80];GetClassNameW(h,c,80);
  if(!wcscmp(c,L"Edit")){first_edit=h;return FALSE;}return TRUE;
}
static void print_text(HWND h) {
  wchar_t w[65536];int n=(int)SendMessageW(h,WM_GETTEXT,65536,(LPARAM)w);
  int k=WideCharToMultiByte(CP_UTF8,0,w,n,NULL,0,NULL,NULL);char *s=malloc((size_t)k+1);
  if(s){WideCharToMultiByte(CP_UTF8,0,w,n,s,k,NULL,NULL);s[k]=0;printf("%s\n",s);free(s);}
}
static BOOL CALLBACK dump(HWND h,LPARAM ignored) {
  (void)ignored;wchar_t cls[128];GetClassNameW(h,cls,128);RECT r;GetWindowRect(h,&r);
  printf("ID=%d CLASS=",GetDlgCtrlID(h));
  char c[512];WideCharToMultiByte(CP_UTF8,0,cls,-1,c,512,NULL,NULL);
  printf("%s RECT=%ld,%ld,%ld,%ld ENABLED=%d TEXT=",c,r.left,r.top,r.right,r.bottom,IsWindowEnabled(h)!=0);print_text(h);return TRUE;
}
static int list(HWND h,int argc,wchar_t **argv) {
  if(argc<5)return 2;HWND l=GetDlgItem(h,_wtoi(argv[3]));int row=_wtoi(argv[4]);
  DWORD pid;GetWindowThreadProcessId(l,&pid);
  HANDLE p=OpenProcess(PROCESS_VM_OPERATION|PROCESS_VM_READ|PROCESS_VM_WRITE,FALSE,pid);if(!p)return 5;
  void *remote=VirtualAllocEx(p,NULL,sizeof(LVITEMW)+8192,MEM_COMMIT|MEM_RESERVE,PAGE_READWRITE);if(!remote){CloseHandle(p);return 6;}
  LVITEMW item={0};item.iItem=row;
  if(!wcscmp(argv[2],L"select")) {
    item.state=LVIS_SELECTED|LVIS_FOCUSED;item.stateMask=item.state;WriteProcessMemory(p,remote,&item,sizeof item,NULL);
    SendMessageW(l,LVM_SETITEMSTATE,row,(LPARAM)remote);
  } else {
    item.iSubItem=argc>5?_wtoi(argv[5]):0;item.pszText=(LPWSTR)((char*)remote+sizeof item);item.cchTextMax=4096;
    WriteProcessMemory(p,remote,&item,sizeof item,NULL);SendMessageW(l,LVM_GETITEMTEXTW,row,(LPARAM)remote);
    wchar_t text[4096]={0};ReadProcessMemory(p,(char*)remote+sizeof item,text,sizeof text,NULL);
    char u[16384];WideCharToMultiByte(CP_UTF8,0,text,-1,u,sizeof u,NULL,NULL);printf("%s\n",u);
  }
  VirtualFreeEx(p,remote,0,MEM_RELEASE);CloseHandle(p);return 0;
}
int wmain(int argc,wchar_t **argv) {
  if(argc==2 && !wcscmp(argv[1],L"editor-ids")){printf("C_DEPLOY=%d\n",C_DEPLOY);return 0;}
  if(argc<3)return 2;HWND h=FindWindowW(argv[1],NULL);if(!h)return 3;
  if(!wcscmp(argv[2],L"dump")){dump(h,0);EnumChildWindows(h,dump,0);return 0;}
  if(!wcscmp(argv[2],L"close")){PostMessageW(h,WM_CLOSE,0,0);return 0;}
  if(!wcscmp(argv[2],L"file") && argc>3){first_edit=NULL;EnumChildWindows(h,find_edit,0);if(!first_edit)return 4;SetWindowTextW(first_edit,argv[3]);PostMessageW(h,WM_COMMAND,IDOK,0);return 0;}
  if(argc>=5 && !wcscmp(argv[2],L"size")){return SetWindowPos(h,NULL,0,0,_wtoi(argv[3]),_wtoi(argv[4]),SWP_NOMOVE|SWP_NOZORDER)?0:5;}
  if(argc<4)return 2;HWND c=GetDlgItem(h,_wtoi(argv[3]));
  if(!wcscmp(argv[2],L"get")){print_text(c);return 0;}
  if(!wcscmp(argv[2],L"set") && argc>4)return SetWindowTextW(c,argv[4])?0:4;
  if(!wcscmp(argv[2],L"enabled")){printf("%d\n",IsWindowEnabled(c)!=0);return 0;}
  if(!wcscmp(argv[2],L"cmd")){PostMessageW(h,WM_COMMAND,_wtoi(argv[3]),0);return 0;}
  if(!wcscmp(argv[2],L"count")){printf("%ld\n",(long)SendMessageW(c,LVM_GETITEMCOUNT,0,0));return 0;}
  if(!wcscmp(argv[2],L"combo") && argc>4){SendMessageW(c,CB_SETCURSEL,_wtoi(argv[4]),0);PostMessageW(h,WM_COMMAND,MAKEWPARAM(_wtoi(argv[3]),CBN_SELCHANGE),(LPARAM)c);return 0;}
  if(!wcscmp(argv[2],L"check") && argc>4){SendMessageW(c,BM_SETCHECK,_wtoi(argv[4])?BST_CHECKED:BST_UNCHECKED,0);return 0;}
  if(!wcscmp(argv[2],L"select") || !wcscmp(argv[2],L"cell"))return list(h,argc,argv);
  return 2;
}
