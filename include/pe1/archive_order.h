#ifndef PE1_ARCHIVE_ORDER_H
#define PE1_ARCHIVE_ORDER_H

#include "common.h"
#include "pe1/byte_order.h"
#include "pe1/resident_tables.h"

/* PE.IMG archives are little-endian. These turn a freshly read one into native
 * values in place, once: on a little-endian host they do nothing. Both return 0
 * if the archive points outside itself, and may then have converted part of it. */

/* Size of the buffer behind g_GameState.scene_load_scratch. */
enum { SCENE_SCRATCH_BYTES = 0x20000 };

/* The header, directory and record tables, models, animations, effect models and
 * the headers of pictures. The rest of what the records point to stays as
 * it was on the disc. */
#if PE1_BIG_ENDIAN
int SceneArchive_ToNative(void *archive, size_t bytes);
#else
static inline int SceneArchive_ToNative(void *archive, size_t bytes) { (void)archive; (void)bytes; return 1; }
#endif

/* A room: the same, the scripts, the floor (collision) data, the background layout
 * and the cameras. Sounds, text and pixels stay as they were on the disc. */
#if PE1_BIG_ENDIAN
int SceneRoom_ToNative(void *room, size_t bytes);
#else
static inline int SceneRoom_ToNative(void *room, size_t bytes) { (void)room; (void)bytes; return 1; }
#endif

/* The two files of the city map (fx_common): its models, and one with text,
 * camera paths and sounds, of which the list of contents and the paths are converted. */
#if PE1_BIG_ENDIAN
int CityModels_ToNative(void *models, size_t bytes);
int CityPaths_ToNative(void *textures, size_t bytes);
#else
static inline int CityModels_ToNative(void *models, size_t bytes) { (void)models; (void)bytes; return 1; }
static inline int CityPaths_ToNative(void *textures, size_t bytes) { (void)textures; (void)bytes; return 1; }
#endif

/* Pictures on their own: a TIM file, or a list of offsets with a TIM file at each.
 * Only their headers are converted; pixels and palettes stay as they were. */
#if PE1_BIG_ENDIAN
int TimImage_ToNative(void *tim, size_t bytes);
int TimTable_ToNative(void *table, size_t bytes);
#else
static inline int TimImage_ToNative(void *tim, size_t bytes) { (void)tim; (void)bytes; return 1; }
static inline int TimTable_ToNative(void *table, size_t bytes) { (void)table; (void)bytes; return 1; }
#endif

/* The title screen's pictures: a count, the offsets and the TIM files, then, at
 * `presets`, eight records of three words with their places on the screen. */
#if PE1_BIG_ENDIAN
int TitleImages_ToNative(void *bundle, size_t bytes, size_t presets);
#else
static inline int TitleImages_ToNative(void *bundle, size_t bytes, size_t presets)
{ (void)bundle; (void)bytes; (void)presets; return 1; }
#endif

/* The resident tables: text, items, levels and glyphs. */
#if PE1_BIG_ENDIAN
int ResidentPack_ToNative(ResidentDataPack *pack, size_t bytes);
#else
static inline int ResidentPack_ToNative(ResidentDataPack *pack, size_t bytes) { (void)pack; (void)bytes; return 1; }
#endif

#endif
