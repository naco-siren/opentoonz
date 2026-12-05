/* The iPad demo shell's way into the core (step 14.1 of
 * doc/nexttoonz_core_noqt.md): a few C functions over the core without Qt,
 * shaped as the engine API's C ABI is meant to be (D3: opaque handles, plain
 * types, no exceptions). A reference for that ABI, not a promise: the shell
 * is made to be thrown away.
 */
#ifndef NEXTTOONZ_DEMO_CORE_H
#define NEXTTOONZ_DEMO_CORE_H

#ifdef __cplusplus
extern "C" {
#endif

/* Registers the image formats (as a host does). Call once, first. */
void nt_demo_init(void);

/* Where the core finds and keeps its files on the iPad (step 18e,
 * decisions Q18-H and Q18-I): `stuff`, the stuff folder (a writable copy
 * the shell makes of the minimal one in its bundle); the standard places:
 * `documents` (Documents), `caches` (Library/Caches), `app_support`
 * (Library/Application Support, also the app's own data); `executable`, the
 * program's path, for TEnv. UTF-8 paths. The shell's arrangement, not where
 * the iPad product is to keep its settings. Call after nt_demo_init. */
void nt_demo_set_places(const char *stuff, const char *documents,
                        const char *caches, const char *app_support,
                        const char *executable);

/* A level: a tlv, a pli, a png sequence ("name..png"), opened from a path
 * (UTF-8). NULL if it cannot be read. */
typedef struct NtDemoLevel NtDemoLevel;
NtDemoLevel *nt_demo_level_open(const char *path);
void nt_demo_level_close(NtDemoLevel *level);

int nt_demo_level_frame_count(const NtDemoLevel *level);
/* 1 for a vector level (drawn by the core's canvas IR and Skia at any
 * scale), 0 for a raster one (its pixels as they are). */
int nt_demo_level_is_vector(const NtDemoLevel *level);
/* The level's size in pixels at scale 1: a raster level's frame, a vector
 * level's drawing area (every frame's bounding box, with a margin). */
void nt_demo_level_size(const NtDemoLevel *level, double *width,
                        double *height);

/* A frame as 32-bit pixels, premultiplied, B G R A in memory (Core
 * Graphics' little-endian, alpha first), the top row first. */
typedef struct {
  int width, height;
  int bytes_per_row;
  unsigned char *pixels;
  double milliseconds; /* reading the frame and drawing it */
} NtDemoImage;

/* Frame `index` (0 to count - 1) at `scale` (a raster level ignores it and
 * gives its own pixels). 0 on failure; free the image with
 * nt_demo_image_free. */
int nt_demo_level_render(NtDemoLevel *level, int index, double scale,
                         NtDemoImage *image);
void nt_demo_image_free(NtDemoImage *image);

/* A scene (.tnz, UTF-8 path), with the project it is in (`project`, the
 * folder of its *_otprj.xml), loaded by toonzlib (step 18f); NULL if it
 * cannot be. Call after nt_demo_set_places. */
typedef struct NtDemoScene NtDemoScene;
NtDemoScene *nt_demo_scene_open(const char *path, const char *project);
void nt_demo_scene_close(NtDemoScene *scene);
int nt_demo_scene_frame_count(const NtDemoScene *scene);
/* The camera's resolution, in pixels. */
void nt_demo_scene_camera_size(const NtDemoScene *scene, int *width,
                               int *height);
/* Frame `index` (0 to count - 1) on the camera stand, as the desktop draws
 * scene icons and printed frames (ToonzScene::renderFrame): the camera's
 * view fitted in width x height, over white. 0 on failure. */
int nt_demo_scene_render(NtDemoScene *scene, int index, int width, int height,
                         NtDemoImage *image);

#ifdef __cplusplus
}
#endif

#endif
