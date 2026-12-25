#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shlobj.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "assets_win.h"
#include "texture_batch.h"
#include "version.h"

/* Standalone Windows asset tool. WIC is used only here/on the PC, never on Xbox.
 * The UI owns the queue. While frozen, the worker only reads source/target paths
 * and posts owned result messages; it never modifies controls or queue state. */
enum {
  I_INPUT=100, I_INPUT_BROWSE, I_SCAN, I_OUTPUT, I_OUTPUT_BROWSE,
  I_ADD, I_CLEAR, I_RECURSIVE, I_FILTER, I_START, I_CANCEL, I_REPORT,
  I_LIST, I_DETAILS, I_PREVIEW_TEXT, I_PROGRESS, I_STATUS,
  M_START=WM_APP+1, M_RESULT, M_DONE
};
#define WIDEN_INNER(s) L##s
#define WIDEN(s) WIDEN_INNER(s)
#define BG RGB(19,23,28)
#define PANEL RGB(28,34,41)
#define FIELD RGB(35,42,50)
#define FG RGB(224,229,232)
#define DIM RGB(147,160,172)
#define ACCENT RGB(231,177,85)

typedef struct { unsigned index; int result; char message[512]; } Result;
typedef struct { HWND window; const TbItem *items; unsigned count; bool nearest; LONG *cancel; } Work;
static struct {
  HINSTANCE instance;
  HWND window,input,output,list,filter,progress,status,details,preview_text;
  HFONT font,bold,title,small;
  HBRUSH background,field;
  TbQueue queue;
  HANDLE thread;
  LONG cancel;
  bool busy,closing;
  int selected;
  uint32_t *preview;
  wchar_t preview_error[512],report[32768],output_folder[32768];
  unsigned done,written,reused,failed;
} A;
static void from_utf8(const char *u,wchar_t *s,int cap) {
  if (!MultiByteToWideChar(CP_UTF8,0,u,-1,s,cap) && cap) *s=0;
}
static void message(const char *u) {
  wchar_t s[1024];from_utf8(u,s,1024);SetWindowTextW(A.status,s);
}
static void error_box(const char *u) {
  wchar_t s[1024];from_utf8(u,s,1024);MessageBoxW(A.window,s,L"PANELKA Texture Tool",MB_OK|MB_ICONWARNING);
}
static bool nearest(void) { return SendMessageW(A.filter,CB_GETCURSEL,0,0)==1; }
static HWND control(const wchar_t *cls,const wchar_t *text,DWORD style,int id) {
  HWND w=CreateWindowExW(!wcscmp(cls,L"EDIT")?WS_EX_CLIENTEDGE:0,cls,text,
    WS_CHILD|WS_VISIBLE|style,0,0,10,10,A.window,(HMENU)(INT_PTR)id,A.instance,NULL);
  SendMessageW(w,WM_SETFONT,(WPARAM)A.font,0);return w;
}
static void text(HDC dc,HFONT font,RECT r,COLORREF c,const wchar_t *s,UINT flags) {
  HGDIOBJ old=SelectObject(dc,font);SetTextColor(dc,c);SetBkMode(dc,TRANSPARENT);
  DrawTextW(dc,s,-1,&r,DT_NOPREFIX|flags);SelectObject(dc,old);
}
static void place(int id,int x,int y,int w,int h) { MoveWindow(GetDlgItem(A.window,id),x,y,w,h,TRUE); }
static void layout(void) {
  RECT r;GetClientRect(A.window,&r);int w=r.right,h=r.bottom;
  place(I_INPUT,120,86,w-472,28);place(I_INPUT_BROWSE,w-340,86,108,28);place(I_SCAN,w-220,86,196,28);
  place(I_OUTPUT,120,126,w-264,28);place(I_OUTPUT_BROWSE,w-132,126,108,28);
  place(I_ADD,24,172,112,32);place(I_CLEAR,148,172,100,32);place(I_RECURSIVE,264,172,156,32);
  place(I_FILTER,484,174,200,170);place(I_START,w-312,172,176,32);place(I_CANCEL,w-124,172,100,32);
  place(I_LIST,24,238,w-392,h-390);place(I_DETAILS,24,h-140,w-392,48);
  place(I_PROGRESS,24,h-80,w-392,14);place(I_STATUS,24,h-56,w-216,38);
  int side=h<760?192:256;
  place(I_REPORT,w-176,h-58,152,30);place(I_PREVIEW_TEXT,w-332,238+side+42,296,92);
  ListView_SetColumnWidth(A.list,0,(w-392)*40/100);ListView_SetColumnWidth(A.list,1,90);
  ListView_SetColumnWidth(A.list,2,(w-392)*60/100-100);
  /* MoveWindow may preserve stale child pixels when controls change width or
   * cross the adaptive preview breakpoint. Repaint children as well as the
   * parent; WS_CLIPCHILDREN means parent invalidation alone is insufficient. */
  RedrawWindow(A.window,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
}
static void paint(void) {
  PAINTSTRUCT ps;HDC dc=BeginPaint(A.window,&ps);RECT r;GetClientRect(A.window,&r);
  FillRect(dc,&r,A.background);int w=r.right,side=r.bottom<760?192:256;
  text(dc,A.title,(RECT){24,15,w-24,46},FG,L"PANELKA  /  TEXTURE TOOL",DT_LEFT|DT_SINGLELINE);
  text(dc,A.small,(RECT){24,48,w-24,68},DIM,L"BATCH ASSET PIPELINE     /     PTX1     /     " WIDEN(PANELKA_VERSION),DT_LEFT|DT_SINGLELINE);
  HBRUSH accent=CreateSolidBrush(ACCENT);FillRect(dc,&(RECT){24,70,w-24,72},accent);DeleteObject(accent);
  text(dc,A.font,(RECT){24,88,116,110},DIM,L"Input folder",DT_SINGLELINE|DT_VCENTER);
  text(dc,A.font,(RECT){24,128,116,150},DIM,L"Output folder",DT_SINGLELINE|DT_VCENTER);
  text(dc,A.font,(RECT){432,176,480,200},DIM,L"Resize",DT_SINGLELINE|DT_VCENTER);
  text(dc,A.bold,(RECT){24,214,w-392,236},FG,L"CONVERSION QUEUE",DT_SINGLELINE);
  text(dc,A.small,(RECT){w-344,216,w-24,236},ACCENT,L"PTX PREVIEW  /  64 x 64",DT_SINGLELINE);
  RECT frame={w-344,238,w-24,238+side+30};HBRUSH panel=CreateSolidBrush(PANEL);FillRect(dc,&frame,panel);DeleteObject(panel);
  int x=w-344+(320-side)/2,y=253;
  if (A.preview) {
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=64;
    info.bmiHeader.biHeight=-64;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,x,y,side,side,0,0,64,64,A.preview,&info,DIB_RGB_COLORS,SRCCOPY);
  } else text(dc,A.font,(RECT){w-328,286,w-40,238+side+10},DIM,*A.preview_error?A.preview_error:L"Select a queued file\nto preview its PTX result",DT_CENTER|DT_WORDBREAK);
  text(dc,A.small,(RECT){w-332,238+side+144,w-32,238+side+190},DIM,
    L"Opaque world tile. Images stretch to square.\n32 custom materials per map; library is separate.\nPS1 dithering is in-game, not baked into PTX.",DT_WORDBREAK);
  EndPaint(A.window,&ps);
}
static void set_row(unsigned i) {
  TbItem *it=&A.queue.items[i];wchar_t detail[600];
  ListView_SetItemText(A.list,(int)i,1,(LPWSTR)tb_state_name(it->state));
  from_utf8(it->message,detail,600);
  ListView_SetItemText(A.list,(int)i,2,*detail?detail:it->relative);
}
static void preview(void) {
  free(A.preview);A.preview=NULL;A.preview_error[0]=0;
  if (A.selected<0 || (unsigned)A.selected>=A.queue.count) {
    SetWindowTextW(A.details,L"");SetWindowTextW(A.preview_text,L"");InvalidateRect(A.window,NULL,FALSE);return;
  }
  const TbItem *it=&A.queue.items[A.selected];char m[512];wchar_t detail[512];
  if (!ew_texture_preview(it->source,nearest(),&A.preview,m,sizeof m)) from_utf8(m,A.preview_error,512);
  from_utf8(it->message,detail,512);
  size_t n=wcslen(it->source)+(it->target?wcslen(it->target):wcslen(it->relative))+wcslen(detail)+100;
  wchar_t *s=malloc(n*sizeof *s);
  if (s) {
    swprintf(s,n,L"Source: %ls\r\nOutput: %ls\r\n%ls",it->source,it->target?it->target:it->relative,detail);
    SetWindowTextW(A.details,s);free(s);
  }
  wchar_t note[700];swprintf(note,700,L"%.240ls\r\nTarget: 64 x 64 pixels / 16,392 bytes\r\nResize: %ls\r\nRGBA storage, opaque RGB\r\nPreview display: nearest filtering.",
    it->relative,nearest()?L"Nearest (pixel art)":L"Area (smooth)");SetWindowTextW(A.preview_text,note);
  InvalidateRect(A.window,NULL,FALSE);
}
static void rebuild(void) {
  SendMessageW(A.list,WM_SETREDRAW,FALSE,0);ListView_DeleteAllItems(A.list);
  A.selected=-1;
  for (unsigned i=0;i<A.queue.count;i++) {
    LVITEMW row={0};row.mask=LVIF_TEXT;row.iItem=(int)i;row.pszText=A.queue.items[i].relative;
    ListView_InsertItem(A.list,&row);set_row(i);
  }
  SendMessageW(A.list,WM_SETREDRAW,TRUE,0);InvalidateRect(A.list,NULL,TRUE);
  if (A.queue.count) { ListView_SetItemState(A.list,0,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED); }
  else preview();
  wchar_t s[200];swprintf(s,200,L"%u files queued. %u unsupported/reparse entries skipped. %u scan errors.",A.queue.count,A.queue.skipped,A.queue.scan_errors);
  SetWindowTextW(A.status,s);
}
static void editable(bool enabled) {
  static const int ids[]={I_INPUT,I_INPUT_BROWSE,I_SCAN,I_OUTPUT,I_OUTPUT_BROWSE,I_ADD,I_CLEAR,I_RECURSIVE,I_FILTER,I_START};
  for (unsigned i=0;i<sizeof ids/sizeof ids[0];i++)EnableWindow(GetDlgItem(A.window,ids[i]),enabled);
  EnableWindow(GetDlgItem(A.window,I_CANCEL),!enabled);
  EnableWindow(GetDlgItem(A.window,I_REPORT),enabled && *A.report);
}
static void browse_folder(HWND edit) {
  BROWSEINFOW bi={0};bi.hwndOwner=A.window;bi.lpszTitle=L"Choose a folder";bi.ulFlags=BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
  PIDLIST_ABSOLUTE id=SHBrowseForFolderW(&bi);wchar_t folder[MAX_PATH];
  if (id) { if (SHGetPathFromIDListW(id,folder)) SetWindowTextW(edit,folder);CoTaskMemFree(id); }
}
static void scan_input(void) {
  wchar_t folder[32768];char m[512];GetWindowTextW(A.input,folder,32768);
  bool recursive=IsDlgButtonChecked(A.window,I_RECURSIVE)==BST_CHECKED;
  bool ok=tb_add_folder(&A.queue,folder,recursive,m,sizeof m);rebuild();if(!ok)error_box(m);
  if(ok && !A.queue.count)message("No supported images found. Add files or choose another input folder.");
}
static void add_files(void) {
  wchar_t *paths=calloc(65536,sizeof *paths);if(!paths){error_box("Out of memory");return;}
  OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=A.window;
  of.lpstrFilter=L"Images / PTX\0*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.gif;*.ptx\0All files\0*.*\0";
  of.lpstrTitle=L"Add textures to the batch queue (multiple selection)";of.lpstrFile=paths;of.nMaxFile=65536;
  of.Flags=OFN_EXPLORER|OFN_ALLOWMULTISELECT|OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR;
  char m[512]="";bool ok=true;
  if(GetOpenFileNameW(&of)) {
    const wchar_t *p=paths+wcslen(paths)+1;
    if(!*p)ok=tb_add_file(&A.queue,paths,NULL,m,sizeof m);
    else for(;*p;p+=wcslen(p)+1) {
      size_t n=wcslen(paths)+wcslen(p)+2;wchar_t *full=malloc(n*sizeof *full);
      if(!full){snprintf(m,sizeof m,"Out of memory");ok=false;break;}
      swprintf(full,n,L"%ls\\%ls",paths,p);bool added=tb_add_file(&A.queue,full,NULL,m,sizeof m);free(full);if(!added){ok=false;break;}
    }
    rebuild();if(!ok)error_box(m);
  } else if(CommDlgExtendedError())error_box("File selection failed or exceeded the multi-select buffer. Add a folder or fewer files at once.");
  free(paths);
}
static DWORD WINAPI worker(void *arg) {
  Work *w=arg;HRESULT hr=CoInitializeEx(NULL,COINIT_MULTITHREADED);unsigned code=FAILED(hr)?3:0;
  for(unsigned i=0;!code && i<w->count;i++) {
    if(InterlockedCompareExchange(w->cancel,0,0)){code=1;break;}
    PostMessageW(w->window,M_START,i,0);
    Result *r=calloc(1,sizeof *r);if(!r){code=2;break;}
    r->index=i;r->result=tb_convert_item(&w->items[i],w->nearest,r->message,sizeof r->message);
    if(!PostMessageW(w->window,M_RESULT,0,(LPARAM)r)){free(r);code=2;break;}
  }
  if(SUCCEEDED(hr))CoUninitialize();
  HWND window=w->window;free(w);PostMessageW(window,M_DONE,code,0);return 0;
}
static void start_batch(void) {
  if(!A.queue.count){message("The queue is empty. Add files or queue an input folder first.");return;}
  GetWindowTextW(A.output,A.output_folder,32768);char m[512];
  if(!tb_targets(&A.queue,A.output_folder,m,sizeof m)){error_box(m);return;}
  Work *w=malloc(sizeof *w);if(!w){error_box("Out of memory");return;}
  *w=(Work){A.window,A.queue.items,A.queue.count,nearest(),&A.cancel};
  A.busy=true;A.done=A.written=A.reused=A.failed=0;A.report[0]=0;InterlockedExchange(&A.cancel,0);
  rebuild();editable(false);SendMessageW(A.progress,PBM_SETRANGE32,0,A.queue.count);SendMessageW(A.progress,PBM_SETPOS,0,0);
  A.thread=CreateThread(NULL,0,worker,w,0,NULL);
  if(!A.thread){free(w);A.busy=false;editable(true);error_box("Cannot start conversion worker");return;}
  message("Converting. Cancel stops after the current file; existing different outputs are never overwritten.");
}
static void complete(unsigned code) {
  WaitForSingleObject(A.thread,INFINITE);CloseHandle(A.thread);A.thread=NULL;
  for(unsigned i=0;i<A.queue.count;i++)if(A.queue.items[i].state==TB_QUEUED || A.queue.items[i].state==TB_WORKING) {
    TbItem *it=&A.queue.items[i];it->state=code>1?TB_FAILED:TB_CANCELLED;
    snprintf(it->message,sizeof it->message,"%s",code>1?"Worker initialization/memory error":"Cancelled before conversion");
    if(code>1)A.failed++;
    set_row(i);
  }
  A.busy=false;char m[512];bool reported=tb_report(&A.queue,A.output_folder,A.report,32768,m,sizeof m);
  editable(true);preview();wchar_t s[1200];
  swprintf(s,1200,L"%ls: %u written, %u reused, %u errors, %u cancelled. Scan warnings: %u. %ls",
    code==1?L"Cancelled":L"Complete",A.written,A.reused,A.failed,A.queue.count-A.written-A.reused-A.failed,A.queue.scan_errors,
    reported?L"UTF-8 CSV report saved in the output folder.":L"WARNING: report could not be saved.");SetWindowTextW(A.status,s);
  if(!reported && !A.closing)error_box(m);
  if(A.closing)DestroyWindow(A.window);
}
static void create_controls(void) {
  A.input=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,I_INPUT);
  control(L"BUTTON",L"Browse...",WS_TABSTOP,I_INPUT_BROWSE);control(L"BUTTON",L"Queue folder",WS_TABSTOP,I_SCAN);
  A.output=control(L"EDIT",L"",ES_AUTOHSCROLL|WS_TABSTOP,I_OUTPUT);control(L"BUTTON",L"Browse...",WS_TABSTOP,I_OUTPUT_BROWSE);
  control(L"BUTTON",L"Add files...",WS_TABSTOP,I_ADD);control(L"BUTTON",L"Clear queue",WS_TABSTOP,I_CLEAR);
  control(L"BUTTON",L"Include subfolders",BS_AUTOCHECKBOX|WS_TABSTOP,I_RECURSIVE);
  A.filter=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_VSCROLL|WS_TABSTOP,I_FILTER);
  SendMessageW(A.filter,CB_ADDSTRING,0,(LPARAM)L"Area / smooth");SendMessageW(A.filter,CB_ADDSTRING,0,(LPARAM)L"Nearest / pixel art");SendMessageW(A.filter,CB_SETCURSEL,0,0);
  control(L"BUTTON",L"Convert queue",BS_DEFPUSHBUTTON|WS_TABSTOP,I_START);control(L"BUTTON",L"Cancel",WS_TABSTOP,I_CANCEL);
  control(L"BUTTON",L"Open CSV report",WS_TABSTOP,I_REPORT);
  A.list=control(WC_LISTVIEWW,L"",LVS_REPORT|LVS_SINGLESEL|LVS_SHOWSELALWAYS|WS_TABSTOP,I_LIST);
  ListView_SetExtendedListViewStyle(A.list,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP);
  ListView_SetBkColor(A.list,FIELD);ListView_SetTextBkColor(A.list,FIELD);ListView_SetTextColor(A.list,FG);
  const wchar_t *columns[]={L"PTX / relative path",L"State",L"Result / error"};
  for(int i=0;i<3;i++){LVCOLUMNW c={0};c.mask=LVCF_TEXT|LVCF_WIDTH;c.pszText=(LPWSTR)columns[i];c.cx=160;ListView_InsertColumn(A.list,i,&c);}
  A.details=control(L"EDIT",L"",ES_READONLY|ES_MULTILINE|ES_AUTOVSCROLL|WS_VSCROLL|WS_TABSTOP,I_DETAILS);
  A.preview_text=control(L"STATIC",L"",0,I_PREVIEW_TEXT);
  A.progress=control(PROGRESS_CLASSW,L"",PBS_SMOOTH,I_PROGRESS);SendMessageW(A.progress,PBM_SETBARCOLOR,0,ACCENT);
  A.status=control(L"STATIC",L"Add images or queue a folder. Select a file for the 64 x 64 preview.",0,I_STATUS);
  wchar_t cwd[32768];if(GetCurrentDirectoryW(32768,cwd))SetWindowTextW(A.input,cwd);
  SetWindowTextW(A.output,L"");editable(true);DragAcceptFiles(A.window,TRUE);
}
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
  switch(msg) {
    case WM_CREATE:A.window=h;create_controls();return 0;
    case WM_SIZE:layout();return 0;
    case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize=(POINT){1110,720};return 0;
    case WM_ERASEBKGND:return 1;
    case WM_PAINT:paint();return 0;
    case WM_CTLCOLORSTATIC:case WM_CTLCOLORBTN:case WM_CTLCOLOREDIT:
      SetTextColor((HDC)wp,FG);SetBkColor((HDC)wp,FIELD);return (LRESULT)A.field;
    case WM_NOTIFY: {
      NMHDR *n=(NMHDR*)lp;
      if(n->idFrom==I_LIST && n->code==LVN_ITEMCHANGED) {
        NMLISTVIEW *v=(NMLISTVIEW*)lp;
        if((v->uChanged&LVIF_STATE) && (v->uNewState&LVIS_SELECTED)) {A.selected=v->iItem;preview();}
      }
      if(n->idFrom==I_LIST && n->code==NM_CUSTOMDRAW) {
        NMLVCUSTOMDRAW *d=(NMLVCUSTOMDRAW*)lp;
        if(d->nmcd.dwDrawStage==CDDS_PREPAINT)return CDRF_NOTIFYITEMDRAW;
        if(d->nmcd.dwDrawStage==CDDS_ITEMPREPAINT) {
          unsigned i=(unsigned)d->nmcd.dwItemSpec;
          if(i<A.queue.count)d->clrText=A.queue.items[i].state==TB_FAILED?RGB(246,131,121):A.queue.items[i].state==TB_WRITTEN?RGB(153,220,172):FG;
          return CDRF_NEWFONT;
        }
      }
      break;
    }
    case WM_COMMAND: {
      int id=LOWORD(wp);
      if(id==I_FILTER && HIWORD(wp)==CBN_SELCHANGE && !A.busy){preview();return 0;}
      if(HIWORD(wp)!=BN_CLICKED)break;
      if(A.busy && id!=I_CANCEL)break;
      switch(id) {
        case I_INPUT_BROWSE:browse_folder(A.input);break;
        case I_OUTPUT_BROWSE:browse_folder(A.output);break;
        case I_SCAN:scan_input();break;
        case I_ADD:add_files();break;
        case I_CLEAR:tb_free(&A.queue);A.report[0]=0;rebuild();editable(true);SendMessageW(A.progress,PBM_SETPOS,0,0);break;
        case I_START:start_batch();break;
        case I_CANCEL:InterlockedExchange(&A.cancel,1);EnableWindow(GetDlgItem(h,I_CANCEL),FALSE);message("Cancelling after the current file...");break;
        case I_REPORT:if(*A.report)ShellExecuteW(h,L"open",A.report,NULL,NULL,SW_SHOWNORMAL);break;
        default:break;
      }
      return 0;
    }
    case WM_DROPFILES: {
      HDROP drop=(HDROP)wp;
      if(!A.busy){UINT n=DragQueryFileW(drop,0xffffffff,NULL,0);char m[512]="";bool ok=true;
        wchar_t path[32768];for(UINT i=0;i<n;i++)if(DragQueryFileW(drop,i,path,32768)) {
          DWORD a=GetFileAttributesW(path);bool added=a!=INVALID_FILE_ATTRIBUTES && (a&FILE_ATTRIBUTE_DIRECTORY)?
            tb_add_folder(&A.queue,path,IsDlgButtonChecked(h,I_RECURSIVE)==BST_CHECKED,m,sizeof m):tb_add_file(&A.queue,path,NULL,m,sizeof m);
          if(!added)ok=false;
        }
        rebuild();if(!ok)error_box(*m?m:"Some dropped inputs could not be queued");
      }
      DragFinish(drop);return 0;
    }
    case M_START:if(wp<A.queue.count){A.queue.items[wp].state=TB_WORKING;set_row((unsigned)wp);}return 0;
    case M_RESULT: {
      Result *r=(Result*)lp;
      if(r->index<A.queue.count) {
        TbItem *it=&A.queue.items[r->index];it->state=r->result==1?TB_WRITTEN:r->result==2?TB_REUSED:TB_FAILED;
        snprintf(it->message,sizeof it->message,"%s",r->message);set_row(r->index);
        A.done++;A.written+=r->result==1;A.reused+=r->result==2;A.failed+=r->result==0;
        SendMessageW(A.progress,PBM_SETPOS,A.done,0);
      }
      free(r);return 0;
    }
    case M_DONE:complete((unsigned)wp);return 0;
    case WM_CLOSE:
      if(A.busy){A.closing=true;InterlockedExchange(&A.cancel,1);EnableWindow(h,FALSE);message("Finishing the current file and saving the report before closing...");}
      else DestroyWindow(h);
      return 0;
    case WM_DESTROY:free(A.preview);tb_free(&A.queue);PostQuitMessage(0);return 0;
    default:break;
  }
  return DefWindowProcW(h,msg,wp,lp);
}
static void usage(void) {
  fprintf(stderr,"PANELKA Texture Tool %s\n"
    "GUI: PanelkaTexture.exe\n"
    "Batch: PanelkaTexture.exe --batch INPUT_FOLDER OUTPUT_FOLDER [--recursive] [--nearest]\n"
    "One: PanelkaTexture.exe --convert INPUT_IMAGE OUTPUT.ptx [--nearest]\n"
    "PTX1 64x64 opaque; sources and different existing targets are never replaced.\n"
    "Batch writes a unique UTF-8 CSV report. Exit 0=success, 1=file/scan errors, 2=usage/setup/report error.\n",PANELKA_VERSION);
}
static void print_wide(const wchar_t *w) {
  int n=WideCharToMultiByte(CP_UTF8,0,w,-1,NULL,0,NULL,NULL);char *s=n?malloc((size_t)n):NULL;
  if(s){WideCharToMultiByte(CP_UTF8,0,w,-1,s,n,NULL,NULL);fprintf(stderr,"%s",s);free(s);}
}
static int cli(int argc,wchar_t **argv) {
  if(argc==1)return -1;
  if(argc==2 && (!wcscmp(argv[1],L"--help") || !wcscmp(argv[1],L"-h"))){usage();return 0;}
  if(argc<4){usage();return 2;}
  bool one=!wcscmp(argv[1],L"--convert"),batch=!wcscmp(argv[1],L"--batch"),nn=false,recursive=false;
  if(!one && !batch){usage();return 2;}
  for(int i=4;i<argc;i++) {
    if(!wcscmp(argv[i],L"--nearest"))nn=true;
    else if(batch && !wcscmp(argv[i],L"--recursive"))recursive=true;
    else {usage();return 2;}
  }
  char m[512];
  if(one){int r=ew_convert_texture(argv[2],argv[3],nn,m,sizeof m);fprintf(stderr,"%s\n",m);return r?0:1;}
  TbQueue q={0};bool scanned=tb_add_folder(&q,argv[2],recursive,m,sizeof m);
  if(!scanned)fprintf(stderr,"SCAN: %s\n",m);
  if(!q.count || !tb_targets(&q,argv[3],m,sizeof m)) {
    fprintf(stderr,"BATCH: %s\n",q.count?m:"No supported images queued");tb_free(&q);return 2;
  }
  unsigned errors=0;
  for(unsigned i=0;i<q.count;i++) {
    TbItem *it=&q.items[i];int r=tb_convert_item(it,nn,it->message,sizeof it->message);
    it->state=r==1?TB_WRITTEN:r==2?TB_REUSED:TB_FAILED;errors+=!r;
    print_wide(it->relative);fprintf(stderr,": %s\n",it->message);
  }
  wchar_t report[32768];bool reported=tb_report(&q,argv[3],report,32768,m,sizeof m);
  fprintf(stderr,"BATCH: %u files, %u errors, %u skipped, %u scan errors\n",q.count,errors,q.skipped,q.scan_errors);
  if(reported){fprintf(stderr,"REPORT: ");print_wide(report);fprintf(stderr,"\n");}else fprintf(stderr,"REPORT ERROR: %s\n",m);
  tb_free(&q);return !reported?2:errors || !scanned?1:0;
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,LPWSTR cmdline,int show) {
  (void)previous;(void)cmdline;
  HRESULT com=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
  int argc=0;wchar_t **argv=CommandLineToArgvW(GetCommandLineW(),&argc);
  if(!argv)return 2;
  int result=cli(argc,argv);LocalFree(argv);
  if(result>=0){if(SUCCEEDED(com))CoUninitialize();return result;}
  if(FAILED(com)){MessageBoxW(NULL,L"Windows COM/WIC initialization failed.",L"PANELKA Texture Tool",MB_OK|MB_ICONERROR);return 2;}
  SetProcessDPIAware();A.instance=instance;A.selected=-1;
  A.font=CreateFontW(-14,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
  A.bold=CreateFontW(-14,0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
  A.title=CreateFontW(-23,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
  A.small=CreateFontW(-12,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
  A.background=CreateSolidBrush(BG);A.field=CreateSolidBrush(FIELD);
  INITCOMMONCONTROLSEX cc={sizeof cc,ICC_LISTVIEW_CLASSES|ICC_PROGRESS_CLASS|ICC_STANDARD_CLASSES};InitCommonControlsEx(&cc);
  WNDCLASSW wc={0};wc.hInstance=instance;wc.lpfnWndProc=proc;wc.lpszClassName=L"PanelkaTextureTool";
  wc.hCursor=LoadCursorW(NULL,IDC_ARROW);wc.hIcon=LoadIconW(NULL,IDI_APPLICATION);RegisterClassW(&wc);
  RECT work;SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0);
  int width=work.right-work.left-32,height=work.bottom-work.top-16;
  if(width>1180)width=1180;
  if(height>840)height=840;
  HWND window=CreateWindowExW(WS_EX_ACCEPTFILES,wc.lpszClassName,L"PANELKA Texture Tool " WIDEN(PANELKA_VERSION),WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,
    work.left+16,work.top+8,width,height,NULL,NULL,instance,NULL);
  if(!window){CoUninitialize();return 2;}
  ShowWindow(window,show);UpdateWindow(window);MSG msg;
  while(GetMessageW(&msg,NULL,0,0)>0)if(!IsDialogMessageW(window,&msg)){TranslateMessage(&msg);DispatchMessageW(&msg);}
  DeleteObject(A.font);DeleteObject(A.bold);DeleteObject(A.title);DeleteObject(A.small);DeleteObject(A.background);DeleteObject(A.field);
  CoUninitialize();return (int)msg.wParam;
}
