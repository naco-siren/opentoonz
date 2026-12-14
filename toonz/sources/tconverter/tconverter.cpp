// tconverter: a shell over the engine API (step 11.1c of
// doc/nexttoonz_core_noqt.md). The command line, the questions and the
// lines it prints, and its exit codes are its own and as they were; the
// conversion is nt::ConvertJob's, on an engine for levels only
// (EngineUse::levels), which sets up what this main() did.

#include "tnzqt.h"
#include "engine/ntconvertjob.h"
#include "ffmpegio.h"
#include "engine/ntengine.h"
#include "engine/ntscene.h"

#include "tcli.h"
#include "tconvert.h"
#include "texception.h"
#include "tfilepath.h"
#include "tglview.h"
#include "toonz/toonzglview.h"
#include "stdfx/shaderfx.h"
#include "tsystem.h"

#if defined(LINUX) || defined(FREEBSD)
#include <QGuiApplication>
#elif !defined(_WIN32) && !defined(MACOSX)
#include <QCoreApplication>
#endif

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

namespace {

std::string utf8(const TFilePath &path) {
  return ::to_string(path.getWideString());
}

//--------------------------------------------------------------------

// Asks before writing over a level that is there.
void doesExist(const TFilePath &fp) {
  std::string msg;
  TFilePath path =
      fp.getParentDir() + (fp.getName() + "." + fp.getDottedType());

  if (TSystem::doesExistFileOrLevel(fp) ||
      TSystem::doesExistFileOrLevel(path)) {
    msg = "File " + fp.getLevelName() + " already exists:";
    std::cout << std::endl << msg << std::endl;

    char answer = ' ';
    while (answer != 'Y' && answer != 'N' && answer != 'y' && answer != 'n') {
      msg = "do you want to replace it? [Y/N] ";
      std::cout << msg;
      std::cin >> answer;

      if (answer == 'N' || answer == 'n') {
        msg = "Conversion aborted.";
        std::cout << std::endl << msg << std::endl;
        exit(1);
      }
    }
  }
}

//--------------------------------------------------------------------

struct Shell {
  bool openingScene     = false;
  bool sceneHadProblems = false;
  bool frameByNumber    = false;  // a tlv source: "Frame 1", else "Frame 0001"
};

// The engine's messages: the warnings, as tconverter printed them.
void onLog(void *context, nt::LogLevel level, const char *message) {
  Shell *shell = static_cast<Shell *>(context);
  if (level != nt::LogLevel::warning) return;
  if (shell->openingScene) {
    shell->sceneHadProblems = true;  // printed with tconverter's words
    return;
  }
  std::cout << message << std::endl;
}

void onFrame(void *context, const nt::ConvertReport &report) {
  if (report.done) return;
  Shell *shell = static_cast<Shell *>(context);
  std::string frame = shell->frameByNumber ? std::to_string(report.frame)
                                           : std::string(report.frameId);
  std::cout << "Frame " << frame << ": conversion failed!" << std::endl;
}

void installGraphics(void *) {
  // Vector levels are drawn through OpenGL where the CPU rasteriser does
  // not draw them (TOfflineGL, and the styles through the seams of
  // doc/nexttoonz_core_noqt.md, 8c).
  TGLView::install();
  ToonzGlView::install();  // toonzlib's OpenGL fallbacks (step 17.1d)
}

}  // namespace

//------------------------------------------------------------------------

int main(int argc, char *argv[]) {
  // Qt behind the core's services, before anything of the core (step 20e of
  // doc/nexttoonz_core_noqt.md)
  TnzQt::installServices();

#if defined(LINUX) || defined(FREEBSD)
  QGuiApplication app(argc, argv);
#elif !defined(_WIN32) && !defined(MACOSX)
  // initUserStuffDir() needs applicationDirPath(), so an instance must exist.
  // QCoreApplication needs no display, unlike QGuiApplication.
  QCoreApplication app(argc, argv);
#endif

  // The engine sets TEnv up first, as this main() did before reading the
  // command line.
  Shell shell;
  nt::EngineConfig config;
  config.programPath     = argv[0];
  config.use             = nt::EngineUse::levels;
  config.log             = &onLog;
  config.logContext      = &shell;
  config.installGraphics = &installGraphics;
  // the GPU fxs' library, as before step 19e when they were in stdfx: the
  // flow paint brush declares itself as it loads (the shader fxs are
  // not declared here, as before)
  initStdFxGl();
  nt::Status status;
  std::unique_ptr<nt::Engine> engine(nt::Engine::create(config, &status));
  if (!engine) {
    std::cout << "Untrapped exception: " << status.message() << std::endl;
    return -1;
  }
  // the movie formats through ffmpeg, which the engine does not register
  // (step 13d of doc/nexttoonz_core_noqt.md); not the audio ones, which
  // tconverter never had
  initFfmpegIo(FfmpegMovies);
  // the sprite sheet, which the engine's initImageIo() no longer registers
  // (step 14d)
  initSpriteSheetIo();

  std::string msg;

  TCli::FilePathArgument srcName("srcName", "Source file");
  TCli::FilePathArgument dstName("dstName", "Target file");
  TCli::QualifierT<TFilePath> tnzName("-s sceneName", "Scene file");
  TCli::RangeQualifier range;
  TCli::IntQualifier width("-w width", "Image width");

  TCli::Usage usage(argv[0]);
  usage.add(srcName + dstName + width + tnzName + range);

  if (!usage.parse(argc, argv)) {
    exit(1);
  }

  try {
  TFilePath dstFilePath = dstName.getValue();
  TFilePath srcFilePath = srcName.getValue();

  if (!TSystem::doesExistFileOrLevel(srcFilePath)) {
    msg = srcFilePath.getLevelName() + " level doesn't exist.";
    std::cout << std::endl << msg << std::endl;
    exit(1);
  }

  msg = "Loading " + srcFilePath.getLevelName();
  std::cout << std::endl << msg << std::endl;

  std::string ext = dstFilePath.getType();
  if (ext.empty()) {
    ext = dstFilePath.getName();
    if (ext.empty()) {
      msg = "Invalid extension!";
      std::cout << msg << std::endl;
      exit(1);
    }
  }

  // an extension alone: next to the source
  if (dstFilePath.getParentDir().isEmpty()) {
    dstFilePath =
        srcFilePath.getParentDir() + (srcFilePath.getName() + "." + ext);
  }

  // The scene's output settings: the format's options and the resampling.
  std::unique_ptr<nt::Scene> scene;
  if (tnzName.isSelected()) {
    TFilePath tnzFilePath = tnzName.getValue();
    if (tnzFilePath.getType() != "tnz") {
      msg = "Invalid scene file: conversion terminated!";
      std::cout << msg << std::endl;
      exit(1);
    }

    if (!TSystem::doesExistFileOrLevel(tnzFilePath)) {
      return -1;
    }

    shell.openingScene = true;
    scene.reset(engine->openScene(utf8(tnzFilePath).c_str(), &status,
                                  nt::SceneOpen::fileOnly));
    shell.openingScene = false;
    if (shell.sceneHadProblems) {
      // (it named the source, not the scene, and still does)
      msg = "There were problems loading the scene " + srcFilePath.getName() +
            ".\n Some files may be missing.";
      std::cout << msg << std::endl;
    }
    if (!scene) {
      msg = "Invalid scene file: conversion terminated!";
      std::cout << msg << std::endl;
      exit(1);
    }
  }

  if (ext == "3gp" || ext == "pli") {
    msg = "Cannot convert to ." + ext + " format.";
    std::cout << msg << std::endl;
    exit(1);
  }

  std::unique_ptr<nt::ConvertJob> job(engine->newConvertJob(
      utf8(srcFilePath).c_str(), utf8(dstFilePath).c_str(), &status));
  if (!job) {
    std::cout << "Untrapped exception: " << status.message() << std::endl;
    return -1;
  }

  doesExist(dstFilePath);

  msg = "Level loaded";
  std::cout << msg << std::endl;
  msg = "Conversion in progress: wait please...";
  std::cout << msg << std::endl;

  if (range.isSelected()) job->setRange(range.getFrom(), range.getTo());
  if (width.isSelected()) job->setWidth(width.getValue());
  if (scene) job->setScene(scene.get());
  shell.frameByNumber = srcFilePath.getType() == "tlv";
  job->setFrameCallback(&onFrame, &shell);

  status = job->run();
  if (status.code() == nt::Code::badInput) {
    // the frames of a tlv not all of a size
    std::cout << status.message() << std::endl;
    exit(1);
  }
  if (!status.ok()) {
    std::cout << "Untrapped exception: " << status.message() << std::endl;
    return -1;
  }

  } catch (TException &e) {
    msg = "Untrapped exception: " + ::to_string(e.getMessage());
    std::cout << msg << std::endl;
    return -1;
  } catch (std::exception &e) {
    msg = "Standard exception: " + std::string(e.what());
    std::cout << msg << std::endl;
    return -1;
  } catch (...) {
    msg = "Unknown exception occurred!";
    std::cout << msg << std::endl;
    return -1;
  }

  engine.reset();

  msg = "Conversion terminated!";
  std::cout << std::endl << msg << std::endl;
  return 0;
}
