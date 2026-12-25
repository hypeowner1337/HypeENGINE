#pragma once
#ifdef _WIN32
#include <windows.h>
#include "level.h"
/* Native Windows image decoder (WIC), never linked into the Xbox title. */
bool ew_import_image(HWND owner, const wchar_t *map_path, bool sky,
                     char relative[LEVEL_ASSET_PATH], char name[LEVEL_NAME_SIZE],
                     char *message, unsigned capacity);
bool ew_import_path(HWND owner, const wchar_t *map_path, const wchar_t *source_path, bool sky,
                    char relative[LEVEL_ASSET_PATH], char name[LEVEL_NAME_SIZE], char *message,
                    unsigned capacity);
bool ew_thumbnail(const wchar_t *path, unsigned size, uint32_t **pixels, char *message, unsigned capacity);
/* Fixed PTX1 world texture tool: 1=created, 2=identical existing file, 0=error.
 * Atomic no-clobber publication; sources and different existing targets survive. */
int ew_convert_texture(const wchar_t *source, const wchar_t *target, bool nearest,
                       char *message, unsigned capacity);
bool ew_texture_preview(const wchar_t *source, bool nearest, uint32_t **pixels,
                         char *message, unsigned capacity);
/* Copy dependencies on Save As / Deploy. Existing different files are NEVER
 * silently overwritten. Identical already-installed assets are reused. */
bool ew_copy_assets(const Level *level, const wchar_t *source_map, const wchar_t *target_map,
                    char *message, unsigned capacity);
#endif
