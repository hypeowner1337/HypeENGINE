#pragma once
/* Native Windows authoring only. No codecs or Win32 code in the title. */
#ifdef _WIN32
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>

enum { TB_MAX_ITEMS = 8192 };
typedef enum { TB_QUEUED, TB_WORKING, TB_WRITTEN, TB_REUSED, TB_FAILED, TB_CANCELLED } TbState;
typedef struct {
  wchar_t *source, *relative, *target;
  TbState state;
  char message[512];
} TbItem;
typedef struct {
  TbItem *items;
  unsigned count, capacity, skipped, scan_errors;
} TbQueue;
void tb_free(TbQueue *q);
bool tb_supported(const wchar_t *path);
/* relative is generated from a scanned folder, or NULL for the basename.
 * Duplicate sources are ignored; different files with the same output name
 * remain in the queue and are handled by the no-clobber converter. */
bool tb_add_file(TbQueue *q, const wchar_t *source, const wchar_t *relative, char *m, unsigned cap);
bool tb_add_folder(TbQueue *q, const wchar_t *folder, bool recursive, char *m, unsigned cap);
bool tb_targets(TbQueue *q, const wchar_t *output_folder, char *m, unsigned cap);
int tb_convert_item(const TbItem *item, bool nearest, char *m, unsigned cap);
const wchar_t *tb_state_name(TbState state);
/* Unique automatic UTF-8 CSV report; never replaces an existing file. */
bool tb_report(const TbQueue *q, const wchar_t *output_folder,
               wchar_t *saved, size_t capacity, char *m, unsigned cap);
#endif
