/* Thumbnail browser: native PC UI only, no codecs or Windows API on Xbox. */
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#include "asset_browser.h"
#include "assets_win.h"
#include <commctrl.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <windows.h>
#include <windowsx.h>
#define THUMB 80
#define MAX_ITEMS 256
extern void atlas_rect(int material, int *x, int *y, int *w, int *h);
typedef struct {
  int material;
  wchar_t label[160], *path;
} Item;
static struct {
  HWND window, list, search, status, apply, path;
  HINSTANCE instance;
  HFONT font;
  HIMAGELIST images;
  Item items[MAX_ITEMS];
  int count;
  bool done, accepted;
  EdAssetChoice *choice;
  const Level *level;
  const int *materials;
  const wchar_t *const *names;
  const uint32_t *atlas;
  int material_count;
} B;
enum { B_SEARCH = 70, B_LIST, B_FOLDER, B_MAP, B_APPLY, B_PATH, B_LOAD };
static HWND child(const wchar_t *cls, const wchar_t *name, DWORD style, int x, int y, int w, int h, int id) {
  HWND c =
      CreateWindowExW(!wcscmp(cls, L"EDIT") ? WS_EX_CLIENTEDGE : 0, cls, name, WS_CHILD | WS_VISIBLE | style,
                      x, y, w, h, B.window, (HMENU)(INT_PTR)id, B.instance, NULL);
  SendMessageW(c, WM_SETFONT, (WPARAM)B.font, 0);
  return c;
}
static void clear(void) {
  ListView_DeleteAllItems(B.list);
  ImageList_RemoveAll(B.images);
  for (int i = 0; i < B.count; i++)
    free(B.items[i].path);
  B.count = 0;
}
static void add_image(const uint32_t *pixels, int sw, int sh, int stride) {
  BITMAPINFO bi = {.bmiHeader = {.biSize = sizeof(BITMAPINFOHEADER),
                                 .biWidth = THUMB,
                                 .biHeight = -THUMB,
                                 .biPlanes = 1,
                                 .biBitCount = 32,
                                 .biCompression = BI_RGB}};
  void *bits = NULL;
  HBITMAP image = CreateDIBSection(NULL, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
  if (!image)
    return;
  uint32_t *dst = bits;
  for (int y = 0; y < THUMB; y++)
    for (int x = 0; x < THUMB; x++)
      dst[y * THUMB + x] = pixels[(y * sh / THUMB) * stride + x * sw / THUMB] | 0xff000000u;
  ImageList_Add(B.images, image, NULL);
  DeleteObject(image);
}
static void filter(void) {
  wchar_t query[160];
  GetWindowTextW(B.search, query, 160);
  CharLowerBuffW(query, (DWORD)wcslen(query));
  SendMessageW(B.list, WM_SETREDRAW, FALSE, 0);
  ListView_DeleteAllItems(B.list);
  for (int i = 0; i < B.count; i++) {
    wchar_t lower[160];
    wcscpy(lower, B.items[i].label);
    CharLowerBuffW(lower, (DWORD)wcslen(lower));
    if (query[0] && !wcsstr(lower, query))
      continue;
    LVITEMW it = {.mask = LVIF_TEXT | LVIF_IMAGE | LVIF_PARAM,
                  .iItem = ListView_GetItemCount(B.list),
                  .pszText = B.items[i].label,
                  .iImage = i,
                  .lParam = i};
    ListView_InsertItem(B.list, &it);
  }
  if (ListView_GetItemCount(B.list))
    ListView_SetItemState(B.list, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
  SendMessageW(B.list, WM_SETREDRAW, TRUE, 0);
  InvalidateRect(B.list, NULL, TRUE);
}
static void map_materials(void) {
  clear();
  for (int pass = 0; pass < 2; pass++)
    for (int i = 0; i < (pass ? B.level->texture_count : B.material_count); i++) {
      int mat = pass ? B.level->textures[i].material : B.materials[i];
      if (mat < 0 || B.count == MAX_ITEMS)
        continue;
      Item *item = &B.items[B.count++];
      item->material = mat;
      if (pass) {
        wchar_t name[128];
        MultiByteToWideChar(CP_UTF8, 0, B.level->textures[i].name, -1, name, 128);
        swprintf(item->label, 160, L"%u  %ls", mat, name);
      } else
        wcsncpy(item->label, B.names[i], 159);
      int x, y, w, h;
      atlas_rect(mat >= 300 && mat <= 303 ? 16 : mat, &x, &y, &w, &h);
      add_image(B.atlas + y * 1024 + x, w, h, 1024);
    }
  SetWindowTextW(B.status, L"Map materials: select a thumbnail, then Apply. Folder images are imported as "
                           L"console-ready 64 x 64 textures.");
  filter();
}
static bool image_extension(const wchar_t *path) {
  const wchar_t *p = wcsrchr(path, L'.');
  if (!p)
    return false;
  static const wchar_t *const ext[] = {L".png", L".jpg", L".jpeg", L".bmp", L".tif", L".tiff", L".gif", L".ptx"};
  for (unsigned i = 0; i < sizeof ext / sizeof ext[0]; i++)
    if (!_wcsicmp(p, ext[i]))
      return true;
  return false;
}
static void load_folder(const wchar_t *path) {
  DWORD attributes = GetFileAttributesW(path);
  if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
      wcslen(path) > 32760) {
    SetWindowTextW(B.status, L"Folder is missing or unreadable. Paste an existing absolute folder path, then "
                             L"Open. Previous thumbnails were kept.");
    return;
  }
  clear();
  size_t len = wcslen(path);
  wchar_t pattern[32768];
  swprintf(pattern, 32768, L"%ls\\*", path);
  WIN32_FIND_DATAW entry;
  HANDLE f = FindFirstFileW(pattern, &entry);
  int skipped = 0;
  HCURSOR old = SetCursor(LoadCursorW(NULL, IDC_WAIT));
  if (f != INVALID_HANDLE_VALUE) {
    do {
      if ((entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || !image_extension(entry.cFileName))
        continue;
      if (B.count == MAX_ITEMS) {
        skipped++;
        continue;
      }
      size_t n = len + wcslen(entry.cFileName) + 2;
      if (n > 32768) {
        skipped++;
        continue;
      }
      wchar_t *full = malloc(n * sizeof *full);
      if (!full) {
        skipped++;
        continue;
      }
      swprintf(full, n, L"%ls\\%ls", path, entry.cFileName);
      uint32_t *pixels = NULL;
      char error[256];
      if (!ew_thumbnail(full, THUMB, &pixels, error, sizeof error)) {
        free(full);
        skipped++;
        continue;
      }
      Item *item = &B.items[B.count++];
      item->material = -1;
      item->path = full;
      wcsncpy(item->label, entry.cFileName, 159);
      item->label[159] = 0;
      add_image(pixels, THUMB, THUMB, THUMB);
      free(pixels);
    } while (FindNextFileW(f, &entry));
    FindClose(f);
  }
  SetCursor(old);
  wchar_t message[512];
  swprintf(
      message, 512,
      L"%d images in %.300ls. %d skipped/unreadable/over limit. Select to Import + Apply; source files stay "
      L"unchanged.",
      B.count, path, skipped);
  SetWindowTextW(B.status, message);
  filter();
}
static void folder(void) {
  BROWSEINFOW bi = {.hwndOwner = B.window,
                    .lpszTitle = L"Choose an image folder; or paste its path in the browser's Folder bar",
                    .ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_EDITBOX};
  PIDLIST_ABSOLUTE pidl = SHBrowseForFolderW(&bi);
  if (!pidl)
    return;
  wchar_t path[MAX_PATH];
  bool selected = SHGetPathFromIDListW(pidl, path) != 0;
  CoTaskMemFree(pidl);
  if (selected) {
    SetWindowTextW(B.path, path);
    load_folder(path);
  }
}
static void accept(void) {
  int row = ListView_GetNextItem(B.list, -1, LVNI_SELECTED);
  if (row < 0)
    return;
  LVITEMW item = {.mask = LVIF_PARAM, .iItem = row};
  if (!ListView_GetItem(B.list, &item) || item.lParam < 0 || item.lParam >= B.count)
    return;
  const Item *i = &B.items[item.lParam];
  B.choice->material = i->material;
  B.choice->source[0] = 0;
  if (i->path)
    wcscpy(B.choice->source, i->path);
  B.accepted = true;
  DestroyWindow(B.window);
}
static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
  case WM_COMMAND:
    switch (LOWORD(wp)) {
    case B_SEARCH:
      if (HIWORD(wp) == EN_CHANGE)
        filter();
      return 0;
    case B_MAP:
      map_materials();
      return 0;
    case B_FOLDER:
      folder();
      return 0;
    case B_LOAD: {
      wchar_t path[32768];
      GetWindowTextW(B.path, path, 32768);
      load_folder(path);
      return 0;
    }
    case IDOK:
    case B_APPLY:
      accept();
      return 0;
    case IDCANCEL:
      DestroyWindow(h);
      return 0;
    }
    break;
  case WM_NOTIFY:
    if (((NMHDR *)lp)->idFrom == B_LIST && ((NMHDR *)lp)->code == NM_DBLCLK) {
      accept();
      return 0;
    }
    break;
  case WM_CLOSE:
    DestroyWindow(h);
    return 0;
  case WM_DESTROY:
    B.done = true;
    return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
bool ew_browse_assets(HWND owner, HINSTANCE instance, HFONT font, const Level *level, const int *materials,
                      const wchar_t *const *names, int count, const uint32_t *atlas, EdAssetChoice *choice) {
  memset(&B, 0, sizeof B);
  B.instance = instance;
  B.font = font;
  B.level = level;
  B.materials = materials;
  B.names = names;
  B.material_count = count;
  B.atlas = atlas;
  B.choice = choice;
  WNDCLASSW wc = {.lpfnWndProc = proc,
                  .hInstance = instance,
                  .lpszClassName = L"PanelkaAssetBrowser",
                  .hCursor = LoadCursorW(NULL, IDC_ARROW),
                  .hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1)};
  RegisterClassW(&wc);
  RECT r;
  GetWindowRect(owner, &r);
  B.window =
      CreateWindowExW(WS_EX_DLGMODALFRAME, wc.lpszClassName, L"Asset Browser - materials, images and ready PTX",
                      WS_CAPTION | WS_SYSMENU | WS_POPUP, (r.left + r.right - 840) / 2,
                      (r.top + r.bottom - 620) / 2, 840, 620, owner, NULL, instance, NULL);
  if (!B.window)
    return false;
  child(L"BUTTON", L"Map materials", WS_TABSTOP, 16, 14, 130, 30, B_MAP);
  child(L"BUTTON", L"Browse folder...", WS_TABSTOP, 154, 14, 130, 30, B_FOLDER);
  B.search = child(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 304, 16, 508, 28, B_SEARCH);
  SendMessageW(B.search, EM_SETCUEBANNER, 0, (LPARAM)L"Search thumbnails...");
  child(L"STATIC", L"Folder:", 0, 16, 61, 45, 24, 0);
  B.path = child(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, 66, 57, 628, 28, B_PATH);
  SendMessageW(B.path, EM_SETCUEBANNER, 0, (LPARAM)L"Paste an absolute image / PTX folder path, then Open");
  child(L"BUTTON", L"Open", WS_TABSTOP, 702, 56, 110, 30, B_LOAD);
  B.list = child(WC_LISTVIEWW, L"", LVS_ICON | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_VSCROLL | WS_TABSTOP,
                 16, 96, 796, 394, B_LIST);
  B.images = ImageList_Create(THUMB, THUMB, ILC_COLOR32, MAX_ITEMS, 0);
  ListView_SetImageList(B.list, B.images, LVSIL_NORMAL);
  ListView_SetIconSpacing(B.list, 126, 126);
  ListView_SetBkColor(B.list, RGB(29, 34, 41));
  ListView_SetTextBkColor(B.list, CLR_NONE);
  ListView_SetTextColor(B.list, RGB(221, 226, 232));
  B.status = child(L"STATIC", L"", 0, 16, 501, 796, 42, 0);
  B.apply =
      child(L"BUTTON", L"Import / Apply selected", WS_TABSTOP | BS_DEFPUSHBUTTON, 500, 548, 190, 30, B_APPLY);
  child(L"BUTTON", L"Cancel", WS_TABSTOP, 702, 548, 110, 30, IDCANCEL);
  map_materials();
  EnableWindow(owner, FALSE);
  ShowWindow(B.window, SW_SHOW);
  SetFocus(B.search);
  MSG m;
  while (!B.done && GetMessageW(&m, NULL, 0, 0) > 0) {
    if (!IsDialogMessageW(B.window, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  }
  /* The window is gone; do not send list messages during cleanup. */
  for (int i = 0; i < B.count; i++)
    free(B.items[i].path);
  ImageList_Destroy(B.images);
  EnableWindow(owner, TRUE);
  SetForegroundWindow(owner);
  return B.accepted;
}
