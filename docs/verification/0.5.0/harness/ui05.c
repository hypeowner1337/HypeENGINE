#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <stdio.h>
#include <wchar.h>
#include <stdlib.h>
#include "commands.h"
static BOOL CALLBACK dump(HWND h,LPARAM unused){(void)unused;wchar_t cls[100],text[512];GetClassNameW(h,cls,100);SendMessageW(h,WM_GETTEXT,512,(LPARAM)text);RECT r;GetWindowRect(h,&r);wprintf(L"%p ID=%d CLASS=%ls RECT=%ld,%ld,%ld,%ld VISIBLE=%d ENABLED=%d TEXT=%ls\n",(void *)h,GetDlgCtrlID(h),cls,r.left,r.top,r.right,r.bottom,IsWindowVisible(h)!=0,IsWindowEnabled(h)!=0,text);return TRUE;}
static BOOL CALLBACK edit(HWND h,LPARAM p){wchar_t c[64];GetClassNameW(h,c,64);if(!wcscmp(c,L"Edit")){*(HWND *)p=h;return FALSE;}return TRUE;}
int wmain(int argc,wchar_t **argv){
 if(argc<2)return 2;
 if(!wcscmp(argv[1],L"ids")){
#define ID(x) printf(#x "=%d\n",x)
 ID(P_APPLY);ID(P_NAME);ID(P_MATERIAL);ID(P_KIND);ID(C_SAVE);ID(C_SAVE_AS);ID(C_OPEN);ID(C_UNDO);ID(C_REDO);ID(C_ROTATE);ID(C_ROTATE_APPLY);ID(C_CLIP);ID(C_CLIP_APPLY);ID(C_VERTEX);ID(C_FACE);ID(C_CYLINDER);ID(C_BEVEL);ID(C_ASSETS);ID(C_SCULPT);ID(C_SCULPT_RADIUS);ID(C_SCULPT_POINT);ID(C_SUBDIVIDE);ID(C_DISPLACE);ID(C_VALIDATE);ID(C_FOCUS);ID(C_MOVE);ID(C_MAXIMIZE);ID(C_CUT);ID(C_GRID_UP);ID(C_GRID_DOWN);ID(C_GROUP_GEOMETRY);ID(C_GROUP_LIGHTS);ID(C_FACE_FIT);ID(C_FACE_WORLD);ID(C_IMPORT_TEX);ID(C_IMPORT_SKY);ID(C_EDITOR_SHOW_ALL);
 return 0;}
 HWND main=FindWindowW(L"PanelkaEditor",NULL),h=main;
 if((!wcscmp(argv[1],L"dialog")||!wcscmp(argv[1],L"button")||!wcscmp(argv[1],L"field"))&&argc>=3)h=FindWindowW(argv[2],NULL);
 if(!h)return 3;
 if(!wcscmp(argv[1],L"get")||!wcscmp(argv[1],L"dialog")){dump(h,0);EnumChildWindows(h,dump,0);return 0;}
 if(!wcscmp(argv[1],L"cmd")&&argc>=3){PostMessageW(h,WM_COMMAND,_wtoi(argv[2]),0);return 0;}
 if(!wcscmp(argv[1],L"set")&&argc>=4)return SetWindowTextW(GetDlgItem(h,_wtoi(argv[2])),argv[3])?0:4;
 if(!wcscmp(argv[1],L"combo")&&argc>=4){HWND c=GetDlgItem(h,_wtoi(argv[2]));SendMessageW(c,CB_SETCURSEL,_wtoi(argv[3]),0);PostMessageW(h,WM_COMMAND,MAKEWPARAM(_wtoi(argv[2]),CBN_SELCHANGE),(LPARAM)c);return 0;}
 if(!wcscmp(argv[1],L"select")&&argc>=3){HWND l=GetDlgItem(h,ID_LIST);SendMessageW(l,LB_SETSEL,FALSE,-1);for(int i=2;i<argc;i++)SendMessageW(l,LB_SETSEL,TRUE,_wtoi(argv[i]));PostMessageW(h,WM_COMMAND,MAKEWPARAM(ID_LIST,LBN_SELCHANGE),(LPARAM)l);return 0;}
 if(!wcscmp(argv[1],L"button")&&argc>=4){PostMessageW(h,WM_COMMAND,_wtoi(argv[3]),0);return 0;}
 if(!wcscmp(argv[1],L"field")&&argc>=5)return SetWindowTextW(GetDlgItem(h,_wtoi(argv[3])),argv[4])?0:4;
 if(!wcscmp(argv[1],L"file")&&argc>=3){h=FindWindowW(L"#32770",NULL);HWND e=NULL;if(!h)return 3;EnumChildWindows(h,edit,(LPARAM)&e);if(!e)return 4;SetWindowTextW(e,argv[2]);PostMessageW(h,WM_COMMAND,IDOK,0);return 0;}
 if(!wcscmp(argv[1],L"browsercount")){h=FindWindowW(L"PanelkaAssetBrowser",NULL);if(!h)return 3;printf("%ld\n",(long)SendMessageW(GetDlgItem(h,71),LVM_GETITEMCOUNT,0,0));return 0;}
 if(!wcscmp(argv[1],L"rows")){HWND l=GetDlgItem(h,ID_LIST);printf("COUNT=%ld SELECTED=%ld\n",(long)SendMessageW(l,LB_GETCOUNT,0,0),(long)SendMessageW(l,LB_GETSELCOUNT,0,0));return 0;}
 if(!wcscmp(argv[1],L"close")){PostMessageW(h,WM_CLOSE,0,0);return 0;}
 return 2;
}
