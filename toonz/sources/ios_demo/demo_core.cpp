// The demo shell's C functions over the core without Qt (demo_core.h, step
// 14.1 of doc/nexttoonz_core_noqt.md): levels read by the image library's
// readers, vector frames drawn by tnzcore's rasteriser (the canvas IR, drawn
// by Skia: Phase 1), colour-mapped ones through their palette. Since step
// 19h the core is set up by the engine API, which also renders the scenes
// with effects.

#include "demo_core.h"

#include "ttextservice_apple.h"

#include "engine/ntengine.h"
#include "engine/ntpixelbuffer.h"
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "stdfx/fxplaceholder.h"
#include "stdfx/shaderprograms.h"
#include "tconvert.h"
#include "tgcddispatcher.h"
#include "tmessage.h"
#include "tsystem.h"
#include "tfilepath.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "traster.h"
#include "trastercm.h"
#include "trasterimage.h"
#include "trop.h"
#include "tropcm.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "tvectorrenderdata.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/stageobjectsdatacore.h"
#include "toonz/tcamera.h"
#include "toonz/tcellcmd.h"
#include "toonz/tcolumncmd.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzfolders.h"
#include "toonz/toonzscene.h"
#include "toonz/viewer/viewerpicture.h"
#include "toonz/tproject.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txsheet.h"
#include "toonz/txsheetcmdcontext.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshlevel.h"
#include "tundo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

struct NtDemoScene {
  ToonzScene scene;
  // what the commands work on (nt_demo_scene_edit)
  TSceneHandleCore sceneHandle;
  TXsheetHandleCore xsheetHandle;
  TObjectHandleCore objectHandle;
  TFxHandleCore fxHandle;
  TColumnHandleCore columnHandle;
  TXsheetCmdContext ctx;
};

struct NtDemoFxScene {
  std::unique_ptr<nt::Scene> scene;
};

struct NtDemoLevel {
  TLevelReaderP reader;
  TLevelP level;
  std::vector<TFrameId> frames;
  bool vector = false;
  TRectD bbox;       // a vector level: every frame's, with a margin
  TDimension size;   // a raster level: its first frame's
};

namespace {

const double kMargin = 8;

// The raster as Core Graphics wants it: B G R A, premultiplied, the top row
// first (a TRaster32P is that on Apple, the bottom row first).
bool toImage(const TRaster32P &ras, NtDemoImage *image) {
  image->width         = ras->getLx();
  image->height        = ras->getLy();
  image->bytes_per_row = image->width * 4;
  image->pixels =
      (unsigned char *)std::malloc((size_t)image->bytes_per_row * image->height);
  if (!image->pixels) return false;
  ras->lock();
  for (int y = 0; y < image->height; ++y)
    std::memcpy(image->pixels + (size_t)(image->height - 1 - y) * image->bytes_per_row,
                ras->pixels(y), image->bytes_per_row);
  ras->unlock();
  return true;
}

// The iPad's standard places (nt_demo_start)
std::wstring g_documents, g_caches, g_appSupport;

std::vector<std::wstring> iPadLocations(TSystem::StandardLocation which,
                                        bool) {
  using L = TSystem::StandardLocation;
  switch (which) {
  case L::Documents:
    return {g_documents};
  case L::Cache:
    return {g_caches};
  case L::AppLocalData:
  case L::GenericData:
    return {g_appSupport};
  case L::Desktop:
  default:
    return {};  // the iPad has none
  }
}

// The engine, made once and kept as long as the program
nt::Engine* g_engine = nullptr;

void engineLog(void*, nt::LogLevel level, const char* message) {
  if (level != nt::LogLevel::info)
    std::fprintf(stderr, "engine: %s\n", message);
}

// The warnings of the core during a render (they come from its thread)
std::mutex g_warningsMutex;
std::vector<std::string> g_warnings;

void keepWarnings(const TMessage& m) {
  const std::string text = messagePlainText(m);
  std::fprintf(stderr, "%s\n", text.c_str());
  if (m.level == TMessage::Info) return;
  std::lock_guard<std::mutex> lock(g_warningsMutex);
  g_warnings.push_back(text);
}

void say(char* out, int size, const std::string& text) {
  if (out && size > 0) std::snprintf(out, size, "%s", text.c_str());
}

// The engine's buffer (R G B A, premultiplied, the top row first) as Core
// Graphics wants it
void keepFrame(void* context, const nt::FrameReport& report) {
  NtDemoImage* image = static_cast<NtDemoImage*>(context);
  if (!report.buffer || report.buffer->format != nt::PixelFormat::rgba8) return;
  const nt::PixelBuffer& b = *report.buffer;
  image->width             = b.width;
  image->height            = b.height;
  image->bytes_per_row     = b.width * 4;
  image->pixels =
      (unsigned char*)std::malloc((size_t)image->bytes_per_row * b.height);
  if (!image->pixels) return;
  for (int y = 0; y < b.height; ++y) {
    const std::uint8_t* in = b.data + y * b.stride;
    unsigned char* out     = image->pixels + (size_t)y * image->bytes_per_row;
    for (int x = 0; x < b.width; ++x, in += 4, out += 4) {
      out[0] = in[2];
      out[1] = in[1];
      out[2] = in[0];
      out[3] = in[3];
    }
  }
}

}  // namespace

extern "C" {

int nt_demo_start(const char* stuff, const char* documents, const char* caches,
                  const char* app_support, const char* executable) {
  if (g_engine) return 1;
  g_documents  = ::to_wstring(std::string(documents));
  g_caches     = ::to_wstring(std::string(caches));
  g_appSupport = ::to_wstring(std::string(app_support));
  TSystem::setStandardLocationsService(&iPadLocations);

  TThread::setMainThreadDispatcher(TThread::gcdMainThreadDispatcher());
  setMessageSink(&keepWarnings);
  const char* const systemPaths[] = {"TOONZROOT", stuff, nullptr};
  nt::EngineConfig config;
  config.programPath = executable;
  config.systemPaths = systemPaths;
  config.log         = &engineLog;
  // OpenCV's effects are not on the iPad: scenes that use them open all the
  // same, and render without them. The shader effects are drawn on the CPU.
  config.installFxs = [](void *) {
    FxPlaceholders::install();
    loadShaderInterfaces(ToonzFolder::getLibraryFolder() +
                         TFilePath("shaders"));
  };
  nt::Status status;
  g_engine = nt::Engine::create(config, &status);
  if (!g_engine)
    std::fprintf(stderr, "nt_demo_start: no engine: %s\n", status.message());
  return g_engine ? 1 : 0;
}

NtDemoLevel *nt_demo_level_open(const char *path) {
  try {
    NtDemoLevel *level = new NtDemoLevel();
    level->reader      = TLevelReaderP(TFilePath(::to_wstring(std::string(path))));
    if (!level->reader) {
      delete level;
      return nullptr;
    }
    level->level = level->reader->loadInfo();
    if (!level->level || level->level->getFrameCount() == 0) {
      delete level;
      return nullptr;
    }
    for (TLevel::Iterator it = level->level->begin(); it != level->level->end();
         ++it)
      level->frames.push_back(it->first);
    TImageP first = level->reader->getFrameReader(level->frames[0])->load();
    if (TVectorImageP vi = first) {
      level->vector = true;
      // one drawing area for every frame, so the drawing does not jump
      // (a frame's strokes find their styles in the level's palette: a
      // frame read alone has none, and its bounding box would be empty)
      for (const TFrameId &fid : level->frames) {
        TVectorImageP v = level->reader->getFrameReader(fid)->load();
        if (!v) continue;
        if (!v->getPalette()) v->setPalette(level->level->getPalette());
        level->bbox += v->getBBox();
      }
      level->bbox = level->bbox.enlarge(kMargin);
    } else if (TToonzImageP ti = first)
      level->size = ti->getRaster()->getSize();
    else if (TRasterImageP ri = first)
      level->size = ri->getRaster()->getSize();
    else {
      delete level;
      return nullptr;
    }
    return level;
  } catch (...) {
    return nullptr;
  }
}

void nt_demo_level_close(NtDemoLevel *level) { delete level; }

int nt_demo_level_frame_count(const NtDemoLevel *level) {
  return level ? (int)level->frames.size() : 0;
}

int nt_demo_level_is_vector(const NtDemoLevel *level) {
  return level && level->vector ? 1 : 0;
}

void nt_demo_level_size(const NtDemoLevel *level, double *width,
                        double *height) {
  if (!level) {
    *width = *height = 0;
  } else if (level->vector) {
    *width  = level->bbox.getLx();
    *height = level->bbox.getLy();
  } else {
    *width  = level->size.lx;
    *height = level->size.ly;
  }
}

int nt_demo_level_render(NtDemoLevel *level, int index, double scale,
                         NtDemoImage *image) {
  std::memset(image, 0, sizeof *image);
  if (!level || index < 0 || index >= (int)level->frames.size()) return 0;
  const auto start = std::chrono::steady_clock::now();
  try {
    TImageP img = level->reader->getFrameReader(level->frames[index])->load();
    TRaster32P out;
    if (TVectorImageP vi = img) {
      // the frame's drawing area at this scale, drawn by the core's
      // rasteriser
      const int lx = std::max(1, (int)(level->bbox.getLx() * scale + 0.5));
      const int ly = std::max(1, (int)(level->bbox.getLy() * scale + 0.5));
      out          = TRaster32P(lx, ly);
      out->clear();
      if (!vi->getPalette()) vi->setPalette(level->level->getPalette());
      TPalette *palette = vi->getPalette();
      const TVectorRenderData rd(
          TScale(scale) * TTranslation(-level->bbox.x0, -level->bbox.y0),
          TRect(0, 0, lx - 1, ly - 1), palette, 0, true, true);
      if (!TVectorRasterizer::draw(out, vi.getPointer(), rd)) return 0;
    } else if (TToonzImageP ti = img) {
      TRasterCM32P cm = ti->getRaster();
      out             = TRaster32P(cm->getSize());
      TPalette *palette = ti->getPalette() ? ti->getPalette()
                                           : level->level->getPalette();
      TRop::convert(out, cm, TPaletteP(palette));
    } else if (TRasterImageP ri = img) {
      TRasterP ras = ri->getRaster();
      out          = ras;
      if (!out) {  // 64-bit or greyscale: as 32-bit
        out = TRaster32P(ras->getSize());
        TRop::convert(out, ras);
      }
    } else
      return 0;
    if (!toImage(out, image)) return 0;
  } catch (...) {
    return 0;
  }
  image->milliseconds = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start)
                            .count();
  return 1;
}

void nt_demo_image_free(NtDemoImage *image) {
  if (!image) return;
  std::free(image->pixels);
  image->pixels = nullptr;
}

namespace {
// whose commands are in the history
const NtDemoScene *g_edited = nullptr;
}  // namespace

NtDemoScene *nt_demo_scene_open(const char *path, const char *project) {
  try {
    Preferences::instance();
    const TFilePath projectDir(::to_wstring(std::string(project)));
    TProjectManager *pm = TProjectManager::instance();
    pm->addProjectsRoot(projectDir.getParentDir());
    pm->setCurrentProjectPath(projectDir +
                              (projectDir.getWideName() + L"_otprj.xml"));
    NtDemoScene *scene = new NtDemoScene();
    try {
      scene->scene.load(TFilePath(::to_wstring(std::string(path))));
    } catch (...) {
      delete scene;
      throw;
    }
    if (scene->scene.getFrameCount() <= 0) {
      std::fprintf(stderr, "nt_demo_scene_open: %s has no frames\n", path);
      delete scene;
      return nullptr;
    }
    scene->sceneHandle.setScene(&scene->scene);
    scene->xsheetHandle.setXsheet(scene->scene.getXsheet());
    scene->ctx.scene  = &scene->sceneHandle;
    scene->ctx.xsheet = &scene->xsheetHandle;
    scene->ctx.object = &scene->objectHandle;
    scene->ctx.fx     = &scene->fxHandle;
    scene->ctx.column = &scene->columnHandle;
    return scene;
  } catch (TException &e) {
    std::fprintf(stderr, "nt_demo_scene_open: %s: %s\n", path,
                 ::to_string(e.getMessage()).c_str());
    return nullptr;
  } catch (std::exception &e) {
    std::fprintf(stderr, "nt_demo_scene_open: %s: %s\n", path, e.what());
    return nullptr;
  } catch (...) {
    std::fprintf(stderr, "nt_demo_scene_open: %s: failed\n", path);
    return nullptr;
  }
}

void nt_demo_scene_close(NtDemoScene *scene) {
  if (scene && g_edited == scene) {
    TUndoManager::manager()->reset();
    g_edited = nullptr;
  }
  delete scene;
}

int nt_demo_scene_frame_count(const NtDemoScene *scene) {
  return scene ? const_cast<ToonzScene &>(scene->scene).getFrameCount() : 0;
}

void nt_demo_scene_camera_size(const NtDemoScene *scene, int *width,
                               int *height) {
  *width = *height = 0;
  if (!scene) return;
  TCamera *camera = const_cast<ToonzScene &>(scene->scene).getCurrentCamera();
  if (!camera) return;
  *width  = camera->getRes().lx;
  *height = camera->getRes().ly;
}

int nt_demo_scene_render(NtDemoScene *scene, int index, int width, int height,
                         NtDemoImage *image) {
  std::memset(image, 0, sizeof *image);
  if (!scene || index < 0 || index >= nt_demo_scene_frame_count(scene) ||
      width <= 0 || height <= 0)
    return 0;
  const auto start = std::chrono::steady_clock::now();
  try {
    TRaster32P out(width, height);
    out->fill(TPixel32(255, 255, 255, 255));
    scene->scene.renderFrame(out, index, 0, false);
    if (!toImage(out, image)) return 0;
  } catch (...) {
    return 0;
  }
  image->milliseconds = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start)
                            .count();
  return 1;
}

int nt_demo_viewer_render(NtDemoScene *scene, int index, const NtDemoView *view,
                          int width, int height, NtDemoImage *image) {
  std::memset(image, 0, sizeof *image);
  if (!scene || !view || index < 0 ||
      index >= nt_demo_scene_frame_count(scene) || width <= 0 || height <= 0)
    return 0;
  const auto start = std::chrono::steady_clock::now();
  try {
    TRaster32P out(width, height);
    ViewerPicture::Options options;
    // fitted to the first frame's camera: the camera may move, the view not
    options.view = TTranslation(view->pan_x, view->pan_y) *
                   TScale(view->zoom) *
                   ViewerPicture::fitCamera(&scene->scene, 0, out->getSize(),
                                            0.9);
    options.in3d       = view->view_3d;
    options.look.pan   = TPointD(view->pan_x, view->pan_y);
    options.look.zoom  = std::sqrt(std::fabs(options.view.det()));
    options.look.phi   = view->phi;
    options.look.theta = view->theta;
    options.table      = view->table;
    options.colorCard  = view->color_card;
    options.camera     = view->camera;
    options.safeAreas  = view->safe_areas;
    options.fieldGuide = view->field_guide;
    if (view->text) options.text = ViewerOverlay::textBy(*textServiceOfApple());
    // the first of stuff/config/safearea.ini
    options.safeAreaList = {{80, 80, TPixel32::Red}, {90, 90, TPixel32::Red}};
    if (!ViewerPicture::draw(out, &scene->scene, index, options)) return 0;
    if (!toImage(out, image)) return 0;
  } catch (...) {
    return 0;
  }
  image->milliseconds = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start)
                            .count();
  return 1;
}

int nt_demo_scene_edit(NtDemoScene *scene, NtDemoEdit edit, int frame,
                       char *message, int size) {
  say(message, size, "");
  if (!scene) return 0;
  TUndoManager *history = TUndoManager::manager();
  if (g_edited != scene) {
    history->reset();
    g_edited = scene;
  }
  try {
    const TXsheetCmdContext &ctx = scene->ctx;
    const int last = scene->scene.getXsheet()->getColumnCount() - 1;
    if (edit == NT_DEMO_UNDO) return history->undo();
    if (edit == NT_DEMO_REDO) return history->redo();
    if (last < 0 || frame < 0) return 0;
    if (edit == NT_DEMO_HOLD_LONGER) {
      int r1 = frame;
      TCellCmd::increaseStepCells(frame, 0, r1, last, ctx);
      return 1;
    }
    if (edit == NT_DEMO_DELETE_CELLS)
      return TCellCmd::deleteCells(frame, 0, frame, last, true, ctx);
    if (edit == NT_DEMO_DUPLICATE_COLUMN) {
      StageObjectsDataCore data;
      data.storeColumns({last}, scene->scene.getXsheet(),
                        StageObjectsDataCore::eDoClone);
      std::set<int> where    = {last + 1};
      const TCmdResult result = TColumnCmd::pasteColumns(where, data, ctx);
      say(message, size, ::to_string(result.error));
      return result.done;
    }
  } catch (TException &e) {
    say(message, size, ::to_string(e.getMessage()));
  } catch (std::exception &e) {
    say(message, size, e.what());
  } catch (...) {
    say(message, size, "failed");
  }
  return 0;
}

void nt_demo_scene_describe(const NtDemoScene *scene, int frame, char *text,
                            int size) {
  say(text, size, "");
  if (!scene) return;
  TXsheet *xsh    = const_cast<ToonzScene &>(scene->scene).getXsheet();
  const int count = xsh->getColumnCount();
  std::string s   = std::to_string(count) + (count == 1 ? " column" : " columns");
  for (int c = 0; c < count; ++c) {
    const TXshCell cell = xsh->getCell(frame, c);
    s += c ? " | " : ": ";
    s += cell.isEmpty() ? std::string("-")
                        : ::to_string(cell.m_level->getName()) + " " +
                              std::to_string(cell.m_frameId.getNumber());
  }
  TUndoManager *history = TUndoManager::manager();
  const int at = g_edited == scene ? history->getCurrentHistoryIndex() : 0;
  if (at > 0)
    s += "\nhistory " + std::to_string(at) + "/" +
         std::to_string(history->getHistoryCount()) + ": " +
         ::to_string(history->getUndoItem(at)->getHistoryString());
  say(text, size, s);
}

NtDemoFxScene* nt_demo_fx_open(const char* path) {
  if (!g_engine) return nullptr;
  nt::Status status;
  std::unique_ptr<nt::Scene> scene(g_engine->openScene(path, &status));
  if (!scene) {
    std::fprintf(stderr, "nt_demo_fx_open: %s: %s\n", path, status.message());
    return nullptr;
  }
  NtDemoFxScene* fx = new NtDemoFxScene();
  fx->scene         = std::move(scene);
  return fx;
}

void nt_demo_fx_close(NtDemoFxScene* scene) { delete scene; }

int nt_demo_fx_frame_count(const NtDemoFxScene* scene) {
  return scene ? scene->scene->frameCount() : 0;
}

int nt_demo_fx_render(NtDemoFxScene* scene, int index, NtDemoImage* image,
                      char* warnings, int size) {
  std::memset(image, 0, sizeof *image);
  say(warnings, size, "");
  if (!scene || index < 0 || index >= nt_demo_fx_frame_count(scene)) return 0;
  {
    std::lock_guard<std::mutex> lock(g_warningsMutex);
    g_warnings.clear();
  }
  const auto start = std::chrono::steady_clock::now();
  nt::Status status;
  std::unique_ptr<nt::RenderJob> job(
      scene->scene->newRenderJob(nullptr, &status));
  if (job) {
    job->setRange(index + 1, index + 1);
    job->setStep(1);
    job->setThreadCount(nt::threadsSingle);
    job->setOutput(nt::Output::buffers);
    job->setFrameCallback(&keepFrame, image);
    status = job->run();
  }
  image->milliseconds = std::chrono::duration<double, std::milli>(
                            std::chrono::steady_clock::now() - start)
                            .count();
  if (!status.ok() || !image->pixels) {
    say(warnings, size, status.ok() ? "no picture" : status.message());
    nt_demo_image_free(image);
    return 0;
  }
  std::string said;
  std::lock_guard<std::mutex> lock(g_warningsMutex);
  for (const std::string& w : g_warnings) said += (said.empty() ? "" : " ") + w;
  say(warnings, size, said);
  return 1;
}

}  // extern "C"
