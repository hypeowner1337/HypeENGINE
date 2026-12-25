#pragma once
#include "level.h"

typedef struct AssetSet AssetSet;
/* PTX1 = 8-byte header: 'PTX1', width u16 LE, height u16 LE; then RGBA bytes,
 * top row first. No packed C structs, native-endian integers or runtime codecs. */
bool asset_image_read(const char *path, unsigned width, unsigned height,
                      uint32_t **pixels, char *message, unsigned capacity);
bool asset_image_write(const char *path, unsigned width, unsigned height,
                       const uint32_t *argb, char *message, unsigned capacity);
bool assets_prepare(const Level *level, const char *map_path, AssetSet **out,
                     char *message, unsigned capacity);
void assets_discard(AssetSet *set);
void assets_commit(AssetSet *set); /* consumes set; base atlas + imported tiles */
void assets_reset(void);
float assets_sky_yaw(void);
#define ASSET_TILE_SIZE 64
#define ASSET_SKY_W 1024
#define ASSET_SKY_H 512
