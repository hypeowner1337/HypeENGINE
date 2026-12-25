#define UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "texture_batch.h"
#include "assets_win.h"

static bool fail(char *m, unsigned cap, const char *s) {
  if (cap) snprintf(m, cap, "%s", s);
  return false;
}
static wchar_t *duplicate(const wchar_t *s) {
  size_t n = wcslen(s) + 1;
  wchar_t *p = malloc(n * sizeof *p);
  if (p) memcpy(p, s, n * sizeof *p);
  return p;
}
static wchar_t *absolute(const wchar_t *s) {
  if (!s || !*s) return NULL;
  DWORD n = GetFullPathNameW(s, 0, NULL, NULL);
  if (!n || n > 32760) return NULL;
  wchar_t *p = calloc((size_t)n + 1, sizeof *p);
  if (p && !GetFullPathNameW(s, n + 1, p, NULL)) { free(p); p = NULL; }
  if (p) for (wchar_t *c = p; *c; c++) if (*c == '/') *c = '\\';
  return p;
}
static wchar_t *join(const wchar_t *a, const wchar_t *b) {
  size_t n = wcslen(a), k = wcslen(b);
  if (n + k + 2 > 32760) return NULL;
  wchar_t *p = malloc((n + k + 2) * sizeof *p);
  if (p) swprintf(p, n + k + 2, L"%ls%ls%ls", a, n && a[n-1] != '\\' ? L"\\" : L"", b);
  return p;
}
static bool safe_relative(const wchar_t *s) {
  if (!s || !*s || *s == '/' || *s == '\\') return false;
  const wchar_t *part = s;
  for (const wchar_t *c = s;; c++) {
    if (*c == ':' || *c == '*' || *c == '?' || *c == '"' || *c < 32) {
      if (*c) return false;
    }
    if (!*c || *c == '/' || *c == '\\') {
      size_t n = (size_t)(c - part);
      if (!n || (n == 1 && *part == '.') || (n == 2 && part[0] == '.' && part[1] == '.')) return false;
      if (!*c) return true;
      part = c + 1;
    }
  }
}
void tb_free(TbQueue *q) {
  for (unsigned i = 0; i < q->count; i++) {
    free(q->items[i].source); free(q->items[i].relative); free(q->items[i].target);
  }
  free(q->items); memset(q, 0, sizeof *q);
}
bool tb_supported(const wchar_t *path) {
  const wchar_t *e = path ? wcsrchr(path, L'.') : NULL;
  static const wchar_t *const ext[] = {L".png",L".jpg",L".jpeg",L".bmp",L".tif",L".tiff",L".gif",L".ptx"};
  for (unsigned i = 0; e && i < sizeof ext / sizeof ext[0]; i++) if (!_wcsicmp(e, ext[i])) return true;
  return false;
}
bool tb_add_file(TbQueue *q, const wchar_t *source, const wchar_t *relative, char *m, unsigned cap) {
  if (cap) m[0] = 0;
  if (!tb_supported(source)) return fail(m, cap, "Supported: PNG, JPEG, BMP, TIFF, GIF, PTX");
  wchar_t *full = absolute(source);
  if (!full) return fail(m, cap, "Invalid or too long input path");
  for (unsigned i = 0; i < q->count; i++) if (!_wcsicmp(full, q->items[i].source)) { free(full); return true; }
  if (!relative) { relative = wcsrchr(full, L'\\'); relative = relative ? relative + 1 : full; }
  if (!safe_relative(relative) || q->count == TB_MAX_ITEMS) {
    free(full); return fail(m, cap, "Unsafe relative path or queue limit (8192 files)");
  }
  wchar_t *name = duplicate(relative);
  if (!name) { free(full); return fail(m, cap, "Out of memory"); }
  for (wchar_t *c = name; *c; c++) if (*c == '/') *c = '\\';
  wchar_t *ext = wcsrchr(name, L'.');
  size_t stem = ext ? (size_t)(ext - name) : wcslen(name);
  wchar_t *output = realloc(name, (stem + 5) * sizeof *name);
  if (!output) { free(name); free(full); return fail(m, cap, "Out of memory"); }
  wcscpy(output + stem, L".ptx");
  if (q->count == q->capacity) {
    unsigned n = q->capacity ? q->capacity * 2 : 64;
    TbItem *p = realloc(q->items, n * sizeof *p);
    if (!p) { free(output); free(full); return fail(m, cap, "Out of memory"); }
    q->items = p; q->capacity = n;
  }
  q->items[q->count++] = (TbItem){.source = full, .relative = output, .state = TB_QUEUED};
  return true;
}
static bool scan(TbQueue *q, const wchar_t *root, const wchar_t *relative, bool recursive,
                 unsigned depth, unsigned *folders, char *m, unsigned cap) {
  if (depth > 32 || ++*folders > TB_MAX_ITEMS) { q->scan_errors++; return fail(m, cap, "Folder depth/count limit reached"); }
  wchar_t *dir = *relative ? join(root, relative) : duplicate(root);
  wchar_t *pattern = dir ? join(dir, L"*") : NULL;
  WIN32_FIND_DATAW fd;
  HANDLE find = pattern ? FindFirstFileW(pattern, &fd) : INVALID_HANDLE_VALUE;
  DWORD error = GetLastError(); free(pattern);
  if (find == INVALID_HANDLE_VALUE) {
    free(dir);
    if (error == ERROR_FILE_NOT_FOUND) return true; /* Empty folder. */
    q->scan_errors++; return fail(m, cap, "Cannot enumerate folder (unreadable or path too long)");
  }
  bool ok = true;
  do {
    if (!wcscmp(fd.cFileName,L".") || !wcscmp(fd.cFileName,L"..")) continue;
    /* No junction/reparse traversal: an input tree must not loop or escape. */
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { q->skipped++; continue; }
    wchar_t *sub = *relative ? join(relative, fd.cFileName) : duplicate(fd.cFileName);
    wchar_t *full = sub ? join(root, sub) : NULL;
    if (!sub || !full) { q->scan_errors++; ok = fail(m,cap,"Input path too long or out of memory"); }
    else if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
      if (recursive && !scan(q,root,sub,true,depth+1,folders,m,cap)) ok = false;
    } else if (tb_supported(fd.cFileName)) {
      if (!tb_add_file(q,full,sub,m,cap)) { q->scan_errors++; ok = false; }
    } else q->skipped++;
    free(full); free(sub);
    if (q->count == TB_MAX_ITEMS || *folders > TB_MAX_ITEMS) { q->scan_errors++; ok = fail(m,cap,"Scan stopped at queue/folder limit"); break; }
  } while (FindNextFileW(find,&fd));
  if (GetLastError() != ERROR_NO_MORE_FILES && ok) { q->scan_errors++; ok = fail(m,cap,"Folder enumeration was interrupted"); }
  FindClose(find); free(dir); return ok;
}
static int compare_items(const void *a, const void *b) {
  const TbItem *x = a, *y = b;
  int c = _wcsicmp(x->relative, y->relative);
  return c ? c : _wcsicmp(x->source, y->source);
}
bool tb_add_folder(TbQueue *q, const wchar_t *folder, bool recursive, char *m, unsigned cap) {
  if (cap) m[0] = 0;
  wchar_t *full = absolute(folder);
  DWORD attr = full ? GetFileAttributesW(full) : INVALID_FILE_ATTRIBUTES;
  if (attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    free(full); return fail(m,cap,"Input folder is missing or unreadable");
  }
  unsigned folders = 0; bool ok = scan(q,full,L"",recursive,0,&folders,m,cap);
  free(full);
  if (!ok && cap && !*m) snprintf(m,cap,"Some files/folders could not be queued; check scan warning count");
  if (q->count > 1) qsort(q->items,q->count,sizeof *q->items,compare_items);
  return ok;
}
bool tb_targets(TbQueue *q, const wchar_t *output_folder, char *m, unsigned cap) {
  if (cap) m[0] = 0;
  wchar_t *full = absolute(output_folder);
  if (!full) return fail(m,cap,"Choose a valid output folder");
  int made = SHCreateDirectoryExW(NULL,full,NULL);
  DWORD attr = GetFileAttributesW(full);
  if ((made != ERROR_SUCCESS && made != ERROR_ALREADY_EXISTS && made != ERROR_FILE_EXISTS) ||
      attr == INVALID_FILE_ATTRIBUTES || !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
    free(full); return fail(m,cap,"Cannot create output folder");
  }
  bool ok = true;
  for (unsigned i = 0; i < q->count; i++) {
    TbItem *item = &q->items[i];
    free(item->target); item->target = join(full,item->relative);
    item->state = TB_QUEUED; item->message[0] = 0;
    if (!item->target) { item->state = TB_FAILED; snprintf(item->message,sizeof item->message,"Output path too long"); ok = false; }
  }
  free(full);
  return ok || fail(m,cap,"One or more output paths are too long; shorten the output folder");
}
int tb_convert_item(const TbItem *item, bool nearest, char *m, unsigned cap) {
  if (!item->target) { fail(m,cap,"Output path has not been prepared"); return 0; }
  wchar_t *dir = duplicate(item->target);
  if (!dir) { fail(m,cap,"Out of memory"); return 0; }
  wchar_t *end = wcsrchr(dir,L'\\');
  if (end) *end = 0;
  int made = SHCreateDirectoryExW(NULL,dir,NULL); free(dir);
  if (made != ERROR_SUCCESS && made != ERROR_ALREADY_EXISTS && made != ERROR_FILE_EXISTS) {
    fail(m,cap,"Cannot create output subfolder"); return 0;
  }
  return ew_convert_texture(item->source,item->target,nearest,m,cap);
}
const wchar_t *tb_state_name(TbState s) {
  static const wchar_t *const names[] = {L"Queued",L"Converting",L"Written",L"Reused",L"ERROR",L"Cancelled"};
  return (unsigned)s < sizeof names / sizeof names[0] ? names[s] : L"?";
}
static bool csv_utf8(FILE *f, const char *s) {
  if (fputc('"',f) == EOF) return false;
  /* Avoid spreadsheet formulas in authored filenames/error text. */
  if (*s && strchr("=+-@\t\r\n",*s) && fputc('\'',f) == EOF) return false;
  for (; *s; s++) {
    if (*s == '"' && fputc('"',f) == EOF) return false;
    if (fputc((unsigned char)*s,f) == EOF) return false;
  }
  return fputc('"',f) != EOF;
}
static bool csv_wide(FILE *f, const wchar_t *s) {
  if (!s) s = L"";
  int n = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,NULL,0,NULL,NULL);
  char *u = n ? malloc((size_t)n) : NULL;
  if (!u) return false;
  bool ok = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,-1,u,n,NULL,NULL) != 0 && csv_utf8(f,u);
  free(u); return ok;
}
bool tb_report(const TbQueue *q, const wchar_t *output_folder,
               wchar_t *saved, size_t capacity, char *m, unsigned cap) {
  if (cap) m[0] = 0;
  if (capacity) *saved = 0;
  wchar_t *dir = absolute(output_folder);
  if (!dir) return fail(m,cap,"Invalid report folder");
  wchar_t temp[32768];
  if (!GetTempFileNameW(dir,L"rpt",0,temp)) { free(dir); return fail(m,cap,"Cannot reserve report file in output folder"); }
  FILE *f = _wfopen(temp,L"wb"); bool ok = f != NULL;
  if (ok) ok = fputs("\xef\xbb\xbfsource,output,status,details,scan_errors,skipped\r\n",f) >= 0;
  for (unsigned i = 0; ok && i < q->count; i++) {
    const TbItem *it = &q->items[i];
    ok = csv_wide(f,it->source) && fputc(',',f) != EOF && csv_wide(f,it->target) &&
         fputc(',',f) != EOF && csv_wide(f,tb_state_name(it->state)) && fputc(',',f) != EOF &&
         csv_utf8(f,it->message) && fprintf(f,",%u,%u\r\n",q->scan_errors,q->skipped) >= 0;
  }
  if (f && fclose(f)) ok = false;
  SYSTEMTIME time; GetLocalTime(&time);
  wchar_t name[100]; bool moved = false;
  for (unsigned i = 1; ok && i < 10000; i++) {
    swprintf(name,100,L"conversion-report-%04u%02u%02u-%02u%02u%02u-%04u.csv",
             time.wYear,time.wMonth,time.wDay,time.wHour,time.wMinute,time.wSecond,i);
    wchar_t *to = join(dir,name);
    if (!to || wcslen(to) >= capacity) { free(to); ok = false; break; }
    if (MoveFileW(temp,to)) { wcscpy(saved,to); moved = true; free(to); break; }
    DWORD e = GetLastError(); free(to);
    if (e != ERROR_ALREADY_EXISTS && e != ERROR_FILE_EXISTS) { ok = false; break; }
  }
  free(dir); if (!moved) DeleteFileW(temp);
  return (ok && moved) || fail(m,cap,"Cannot save complete report (existing reports were not replaced)");
}
