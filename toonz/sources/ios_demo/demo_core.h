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

/* Where the core finds and keeps its files on the iPad (step 18e,
 * decisions Q18-H and Q18-I): `stuff`, the stuff folder (a writable copy
 * the shell makes of the minimal one in its bundle); the standard places:
 * `documents` (Documents), `caches` (Library/Caches), `app_support`
 * (Library/Application Support, also the app's own data); `executable`, the
 * program's path, for TEnv. UTF-8 paths. The shell's arrangement, not where
 * the iPad product is to keep its settings.
 *
 * Then makes the engine (nt::Engine, since step 19h), which sets the core
 * up: the image formats, the colour styles, the effects, the thread pool,
 * with the iPad's main thread dispatcher, and placeholders for the effects
 * the iPad does not have. Call once, first, on the main thread. 0 when
 * there is no engine (the reason on standard error). */
int nt_demo_start(const char* stuff, const char* documents, const char* caches,
                  const char* app_support, const char* executable);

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
 * cannot be. Call after nt_demo_start. */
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

/* The same frame as the desktop's viewer shows it, without its tools (step 3
 * of doc/nexttoonz_phase3_canvas.md): what is around the camera too, the
 * table, the overlays, from anywhere. */
typedef struct {
  double zoom;       /* 1: the camera's frame takes up 0.9 of the picture */
  double pan_x, pan_y; /* where that frame's centre is from the picture's,
                          in pixels, y up */
  int table, color_card, camera, safe_areas, field_guide; /* 0 or 1 */
  int text; /* the camera's name and the field guide's numbers, in the
               system's font: other pixels on another system */
  int view_3d;        /* the 3D view instead (step 5): the planes one behind
                         the other, with the same pan and zoom */
  double phi, theta;  /* turned by, in degrees: -90 to 90, 0 to 90 */
} NtDemoView;
/* 0 on failure. */
int nt_demo_viewer_render(NtDemoScene *scene, int index, const NtDemoView *view,
                          int width, int height, NtDemoImage *image);

/* The commands on the xsheet (step 21g): toonzlib's, the ones the desktop
 * application calls. The scene's file is not touched. `frame` is the row (0
 * to count - 1). There is one history, of the scene edited last: editing
 * another one empties it. */
typedef enum {
  NT_DEMO_HOLD_LONGER,      /* every drawing at `frame` held one frame more */
  NT_DEMO_DUPLICATE_COLUMN, /* the last column once more, after it */
  NT_DEMO_DELETE_CELLS,     /* the cells at `frame`; the next ones move up */
  NT_DEMO_UNDO,
  NT_DEMO_REDO
} NtDemoEdit;
/* 1 if it did something; otherwise `message` may say why not. */
int nt_demo_scene_edit(NtDemoScene *scene, NtDemoEdit edit, int frame,
                       char *message, int size);
/* What is in the sheet at `frame`, and the last command of the history, in
 * UTF-8, at most `size` bytes. */
void nt_demo_scene_describe(const NtDemoScene *scene, int frame, char *text,
                            int size);

/* A scene with its effects, rendered through the engine API (nt::Scene,
 * nt::RenderJob; step 19h, decision Q19-F): what tcomposer renders. The
 * project is found from the scene's folder (scenes.xml). NULL if it cannot
 * be opened. */
typedef struct NtDemoFxScene NtDemoFxScene;
NtDemoFxScene* nt_demo_fx_open(const char* path);
void nt_demo_fx_close(NtDemoFxScene* scene);
int nt_demo_fx_frame_count(const NtDemoFxScene* scene);
/* Frame `index` (0 to count - 1) at the camera's resolution, one thread.
 * What the render had to leave out (an effect the iPad does not have, text
 * with no text service) is said in `warnings` (UTF-8, at most `size` bytes,
 * "" when nothing). 0 on failure, and `warnings` says why. On the main
 * thread; it handles the main thread's events while it waits. */
int nt_demo_fx_render(NtDemoFxScene* scene, int index, NtDemoImage* image,
                      char* warnings, int size);

#ifdef __cplusplus
}
#endif

#endif
