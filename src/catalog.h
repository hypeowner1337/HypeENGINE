#pragma once
#include "level.h"
#define CATALOG_MAX_MAPS 32
#define CATALOG_PATH 1024

typedef struct { char name[LEVEL_NAME_SIZE], path[CATALOG_PATH]; } CatalogMap;
typedef struct { CatalogMap maps[CATALOG_MAX_MAPS]; int count; } LevelCatalog;
/* Entry zero is always the explicitly labelled embedded campaign. Directory
 * enumeration is data-only: adding a .pmap requires no XEX compilation. */
bool catalog_scan(LevelCatalog *catalog, const char *directory);
