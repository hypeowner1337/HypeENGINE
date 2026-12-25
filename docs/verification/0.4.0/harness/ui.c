#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include "commands.h"
static HWND main_window(void){return FindWindowW(L"PanelkaEditor",NULL);}
static BOOL CALLBACK list(HWND h,LPARAM p){
 wchar_t cls[128],text[1024];GetClassNameW(h,cls,128);GetWindowTextW(h,text,1024);RECT r;GetWindowRect(h,&r);
 wprintf(L"%p ID=%d CLASS=%ls RECT=%ld,%ld,%ld,%ld TEXT=%ls\n",(void *)h,GetDlgCtrlID(h),cls,r.left,r.top,r.right,r.bottom,text);(void)p;return TRUE;
}
static BOOL CALLBACK edits(HWND h,LPARAM p){wchar_t cls[80];GetClassNameW(h,cls,80);if(!wcscmp(cls,L"Edit")){*(HWND *)p=h;return FALSE;}return TRUE;}
int wmain(int argc,wchar_t **argv){
 if(argc<2)return 2;HWND h=main_window();if(argc>=3 && !wcscmp(argv[1],L"dialog"))h=FindWindowW(argv[2],NULL);
 if(!h){fwprintf(stderr,L"NO WINDOW\n");return 3;}
 if(!wcscmp(argv[1],L"stats")){wchar_t title[512];GetWindowTextW(h,title,512);wprintf(L"TITLE=%ls LIST=%ld KIND=%ld MAT=%ld\n",title,(long)SendMessageW(GetDlgItem(h,ID_LIST),LB_GETCOUNT,0,0),(long)SendMessageW(GetDlgItem(h,1000+P_KIND),CB_GETCURSEL,0,0),(long)SendMessageW(GetDlgItem(h,1000+P_MATERIAL),CB_GETCURSEL,0,0));return 0;}
 if(!wcscmp(argv[1],L"get") || !wcscmp(argv[1],L"dialog")){list(h,0);EnumChildWindows(h,list,0);return 0;}
 if(!wcscmp(argv[1],L"cmd")&&argc>=3){PostMessageW(h,WM_COMMAND,(WPARAM)_wtoi(argv[2]),0);return 0;}
 if(!wcscmp(argv[1],L"set")&&argc>=4){h=GetDlgItem(h,_wtoi(argv[2]));return SetWindowTextW(h,argv[3])?0:4;}
 if(!wcscmp(argv[1],L"combo")&&argc>=4){h=GetDlgItem(h,_wtoi(argv[2]));SendMessageW(h,CB_SETCURSEL,_wtoi(argv[3]),0);return 0;}
 if(!wcscmp(argv[1],L"select")&&argc>=3){HWND l=GetDlgItem(h,ID_LIST);SendMessageW(l,LB_SETSEL,FALSE,-1);SendMessageW(l,LB_SETSEL,TRUE,_wtoi(argv[2]));SendMessageW(h,WM_COMMAND,MAKEWPARAM(ID_LIST,LBN_SELCHANGE),(LPARAM)l);return 0;}
 if(!wcscmp(argv[1],L"number")&&argc>=3){h=FindWindowW(L"PanelkaNumber",NULL);HWND e=NULL;if(!h)return 5;EnumChildWindows(h,edits,(LPARAM)&e);if(!e)return 6;SetWindowTextW(e,argv[2]);PostMessageW(h,WM_COMMAND,IDOK,0);return 0;}
 if(!wcscmp(argv[1],L"file")&&argc>=3){h=FindWindowW(L"#32770",NULL);if(!h)return 5;HWND e=NULL;EnumChildWindows(h,edits,(LPARAM)&e);if(!e)return 6;SetWindowTextW(e,argv[2]);PostMessageW(h,WM_COMMAND,IDOK,0);return 0;}
 if(!wcscmp(argv[1],L"ok")){HWND d=FindWindowW(L"#32770",NULL);if(!d)return 5;PostMessageW(d,WM_COMMAND,IDOK,0);return 0;}
 if(!wcscmp(argv[1],L"close")){PostMessageW(h,WM_CLOSE,0,0);return 0;}
 return 2;
}
