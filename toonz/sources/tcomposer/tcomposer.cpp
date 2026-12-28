#define _CRT_SECURE_NO_WARNINGS (1)   // Warning treated as errors
#define _CRT_SECURE_NO_DEPRECATE (1)  // use of fopen deprecated

// tcomposer renders a scene to files. Since step 11c of
// doc/nexttoonz_core_noqt.md it is a shell over the engine API
// (include/engine/): what is left here is its command line, the render
// farm (-farm, -id, -tmsg), tcomposer.log, the lines it prints and its exit
// codes, all as they were (tests/cli/test_tcomposer_cli.py). The engine sets
// up the core, opens the scene and renders it.

// The engine API
#include "tnzqt.h"
#include "engine/ntengine.h"
#include "ffmpegio.h"
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"

// TFarmController includes
#include "tfarmcontroller.h"

// TnzLib includes
#include "toonz/tlog.h"

// TnzBase includes
#include "tcli.h"
#include "tenv.h"

// TnzCore includes
#include "tbigmemorymanager.h"
#include "tconvert.h"
#include "timagecache.h"
#include "tmsgcore.h"
#include "tstopwatch.h"
#include "tsystem.h"
#include "tthread.h"

// The desktop OpenGL (tnzglview) and the plugins (tnzfxplugins): the engine does
// not link them, tcomposer installs them through its hooks (decision Q11-F)
#include "tglview.h"
#include "toonz/toonzglview.h"
#include "toonz/toonzfolders.h"
#include "stdfx/shaderfx.h"
#include "fxplugins/pluginloader.h"

// Qt includes
#include <QApplication>

#ifdef _WIN32
#ifndef x64
#include <float.h>
#endif
#endif

#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

//==================================================================================

using namespace std;

using namespace TCli;
typedef ArgumentT<TFilePath> FilePathArgument;
typedef QualifierT<TFilePath> FilePathQualifier;

namespace {

const char *systemVarPrefix = "TOONZ";

//========================================================================
//
// fatalError
//
//------------------------------------------------------------------------

void fatalError(string msg) {
#ifdef _WIN32
  std::cout << msg << std::endl;
  // MessageBox(0,msg.c_str(),"Fatal error",MB_ICONERROR);
  exit(1);
#else
  // TODO: Come si fa ad aggiungere un messaggio di errore qui?
  std::cout << msg << std::endl;
  abort();
#endif
}

}  // namespace

//==============================================================================================

namespace {
TStopWatch Sw1;
TStopWatch Sw2;

bool UseRenderFarm = false;
QString FarmControllerName;
int FarmControllerPort;

TFarmController *FarmController = 0;
TUserLogAppend *m_userLog       = 0;
QString TaskId;

//-------------------------------------------------------------------------------

void tcomposerRunOutOfContMemHandler(unsigned long size) {
  string msg("Run out of contiguous memory: tried to allocate " +
             std::to_string(size >> 10) + " KB");
  cout << msg << endl;
  m_userLog->error(msg);

  // The task will necessarily do something wrong. So we quit with an error
  // code.
  TImageCache::instance()->clear(true);
  exit(2);
}

//-------------------------------------------------------------------------------

// The engine's messages: tcomposer printed them on stdout and in its log
// (the errors on stderr); before tcomposer.log is open, only printed.
void engineLog(void *, nt::LogLevel level, const char *message) {
  std::string msg(message);
  switch (level) {
  case nt::LogLevel::info:
    if (msg.compare(0, 8, "Loading ") == 0) cout << endl;
    cout << msg << endl;
    if (m_userLog) m_userLog->info(msg);
    break;
  case nt::LogLevel::warning:
    cout << msg << endl;
    if (m_userLog) m_userLog->error(msg);
    break;
  case nt::LogLevel::error:
    cerr << msg << endl;
    if (m_userLog) m_userLog->error(msg);
    break;
  }
}

void loadPlugins(void *) {
  PluginLoader::load();
}

void installGraphics(void *) {
  TGLView::install();
  ToonzGlView::install();  // toonzlib's OpenGL fallbacks (step 17.1d)
}

// The shader fxs, declared from their interfaces where the engine did it
// until step 19e (the GPU fxs are the desktop's, tnzstdfxgl)
void installFxs(void*) {
  installShaderFxs(ToonzFolder::getLibraryFolder() + TFilePath("shaders"));
}

//-------------------------------------------------------------------------------

void farmProgress(int done, int total, int frame, FrameState state) {
  if (!FarmController) return;
  try {
    FarmController->taskProgress(TaskId, done, total, frame, state);
  } catch (...) {
    string msg = "Unable to connect to " + std::to_string(FarmControllerPort) +
                 "@" + FarmControllerName.toStdString();
    cout << msg;
    m_userLog->error(msg);
  }
}

// What tcomposer's two render listeners printed for each frame.
struct FrameCounts {
  nt::RenderJob *job = nullptr;
  int completed = 0, failed = 0;
};

void onFrame(void *context, const nt::FrameReport &report) {
  FrameCounts &counts = *static_cast<FrameCounts *>(context);
  string msg = report.file;
  if (report.column >= 0)  // multimedia
    msg += ", column " + std::to_string(report.column) + ", frame " +
           std::to_string(report.frame);
  if (report.done) {
    msg += " computed";
    cout << msg << endl;
    m_userLog->info(msg);
    if (report.column < 0) DVGui::info(QString::fromStdString(msg));
    farmProgress(counts.completed + counts.failed, counts.job->framesTotal(),
                 report.frame, FrameDone);
    counts.completed++;
  } else {
    msg += " failed";
    if (*report.message) msg += string(": ") + report.message;
    cout << msg << endl;
    m_userLog->error(msg);
    farmProgress(counts.completed + counts.failed, counts.job->framesTotal(),
                 report.frame, FrameFailed);
    counts.failed++;
  }
}

}  // namespace

//==============================================================================================

int main(int argc, char *argv[]) {
  // Qt behind the core's services, before anything of the core (step 20e of
  // doc/nexttoonz_core_noqt.md)
  TnzQt::installServices();

  TCli::UsageLine usageLine;
  //  setCurrentModule("tcomposer");
  TCli::FilePathArgument srcName("srcName", "Source file");
  FilePathQualifier dstName("-o dstName", "Target file");
  RangeQualifier range;
  IntQualifier stepOpt("-step n", "Step");
  IntQualifier shrinkOpt(
      "-shrink n", "Render scale: positive n reduces; negative n enlarges");
  IntQualifier multimedia("-multimedia n", "Multimedia rendering mode");
  StringQualifier farmData("-farm data", "TFarm Controller");
  StringQualifier idq("-id n", "id");
  StringQualifier nthreads("-nthreads n", "Number of rendering threads");
  StringQualifier tileSize("-maxtilesize n",
                           "Enable tile rendering of max n MB per tile");
  StringQualifier tmsg("-tmsg val", "only internal use");

  usageLine = srcName + dstName + range + stepOpt + shrinkOpt + multimedia +
              farmData + idq + nthreads + tileSize + tmsg;

  // system path qualifiers
  std::map<QString, std::unique_ptr<TCli::QualifierT<TFilePath>>>
      systemPathQualMap;
  QString qualKey  = QString("%1ROOT").arg(systemVarPrefix);
  QString qualName = QString("-%1 folderpath").arg(qualKey);
  QString qualHelp =
      QString(
          "%1 path. It will automatically set other system paths to %1 "
          "unless individually specified with other qualifiers.")
          .arg(qualKey);
  systemPathQualMap[qualKey].reset(new TCli::QualifierT<TFilePath>(
      qualName.toStdString(), qualHelp.toStdString()));
  usageLine = usageLine + *systemPathQualMap[qualKey];

  const std::map<std::string, std::string> &spm = TEnv::getSystemPathMap();
  for (auto itr = spm.begin(); itr != spm.end(); ++itr) {
    qualKey = QString("%1%2")
                  .arg(systemVarPrefix)
                  .arg(QString::fromStdString((*itr).first));
    qualName = QString("-%1 folderpath").arg(qualKey);
    qualHelp = QString("%1 path.").arg(qualKey);
    systemPathQualMap[qualKey].reset(new TCli::QualifierT<TFilePath>(
        qualName.toStdString(), qualHelp.toStdString()));
    usageLine = usageLine + *systemPathQualMap[qualKey];
  }

  Usage usage(argv[0]);
  usage.add(usageLine);
  if (!usage.parse(argc, argv)) exit(1);

  // the system paths for the engine: name, folder, ..., null
  std::vector<std::string> systemPathStrings;
  for (auto q_itr = systemPathQualMap.begin(); q_itr != systemPathQualMap.end();
       ++q_itr) {
    if (q_itr->second->isSelected()) {
      systemPathStrings.push_back(q_itr->first.toStdString());
      systemPathStrings.push_back(
          q_itr->second->getValue().getQString().toStdString());
    }
  }
  std::vector<const char *> systemPaths;
  for (const std::string &s : systemPathStrings) systemPaths.push_back(s.c_str());
  systemPaths.push_back(nullptr);

  // fonts and the shader fxs need an application object, which the engine
  // does not make (step 20f of doc/nexttoonz_core_noqt.md)
  TnzQt::disableWindowStateRestoration();
  TnzQt::stayOutOfTheDock();
  QApplication app(argc, argv);
  TnzQt::nameApplication();
  // the object the shader fxs' context hangs from (ShadingContextManager)
  std::unique_ptr<QObject> mainScope(new QObject(&app));
  mainScope->setObjectName("mainScope");

#ifdef _WIN32
#ifndef x64
  // Store the floating point control word. It will be re-set (it is quite
  // unclear why it should be changed, but the fact is that otherwise
  // tcomposer's rendering would not be the same as in toonz).
  unsigned int fpWord = 0;
  _controlfp_s(&fpWord, 0, 0);
#endif
#endif

  // Install run out of contiguous memory callback
  TBigMemoryManager::instance()->setRunOutOfContiguousMemoryHandler(
      &tcomposerRunOutOfContMemHandler);

  // tmsg must be set as soon as it's possible
  int i;
  for (i = 0; i < argc; i++) {
    QString str = argv[i];
    if (str == "-tmsg") {
      TMsgCore::instance()->connectTo(argv[i + 1]);
      break;
    }
  }
  if (i == argc) TMsgCore::instance()->connectTo("");
  // the core's messages go to the farm, as before step 13c
  TMsgCore::installAsMessageSink();

  // the GPU fxs' library: the flow paint brush declares itself as it
  // loads (step 19e)
  initStdFxGl();

  nt::EngineConfig config;
  config.programPath     = argv[0];
  config.systemPaths     = systemPaths.data();
  config.log             = engineLog;
  config.loadPlugins     = loadPlugins;
  config.installGraphics = installGraphics;
  config.installFxs      = installFxs;
  nt::Status status;
  std::unique_ptr<nt::Engine> engine(nt::Engine::create(config, &status));
  if (!engine) fatalError(status.message());
  // the movie and audio formats through ffmpeg, which the engine does not
  // register (step 13d of doc/nexttoonz_core_noqt.md)
  initFfmpegIo(FfmpegAll);
  // the sprite sheet, which the engine's initImageIo() no longer registers
  // (step 14d)
  initSpriteSheetIo();
  // No runner for the external program fx: it starts no program (decision
  // Q13f-C, known issue 76); ffmpegio's installExternalProgramRunner() is
  // kept for the day the fx is mended.

  TFilePath lRootDir    = TEnv::getStuffDir() + "toonzfarm";
  TFilePath logFilePath = lRootDir + "tcomposer.log";
  m_userLog             = new TUserLogAppend(logFilePath);

  TaskId       = QString::fromStdString(idq.getValue());
  string fdata = farmData.getValue();
  if (fdata.empty())
    UseRenderFarm = false;
  else {
    UseRenderFarm         = true;
    string::size_type pos = fdata.find('@');
    if (pos == string::npos)
      UseRenderFarm = false;
    else {
      FarmControllerPort = std::stoi(fdata.substr(0, pos));
      FarmControllerName = QString::fromStdString(fdata.substr(pos + 1));
    }
  }

  if (UseRenderFarm) {
    TFarmControllerFactory factory;
    factory.create(FarmControllerName, FarmControllerPort, &FarmController);
  }

  Sw1.start();
  Sw2.start();
  std::unique_ptr<nt::Scene> scene(engine->openScene(
      ::to_string(srcName.getValue().getWideString()).c_str(), &status));
  Sw2.stop();
  if (!scene) return -2;

  // The render threads free their last tasks, and the fxs with them, after
  // the last frame is out: wait for them, once the job is gone and before
  // the rest is, or they went on while exit() destroyed what they use (known
  // issue 26: a crash in an fx's OpenGL context).
  struct RenderThreads {
    ~RenderThreads() { TThread::shutdown(); }
  } renderThreads;
  std::unique_ptr<nt::RenderJob> job(scene->newRenderJob(
      dstName.isSelected()
          ? ::to_string(dstName.getValue().getWideString()).c_str()
          : nullptr,
      &status));
  if (!job) {
    cout << "Untrapped exception: " << status.message() << endl;
    m_userLog->error(string("Untrapped exception: ") + status.message());
    return -1;
  }

  string msg = "Generating " + TFilePath(::to_wstring(job->outputPath())).getName();
  cout << endl << "Generating " << job->outputPath() << " " << endl << endl;
  m_userLog->info(msg);

  if (range.isSelected()) job->setRange(range.getFrom(), range.getTo());
  if (stepOpt.isSelected()) job->setStep(stepOpt.getValue());
  if (shrinkOpt.isSelected()) job->setShrink(shrinkOpt.getValue());
  if (multimedia.isSelected()) job->setMultimedia(multimedia.getValue());

  if (nthreads.isSelected()) {
    QString threadCountStr = QString::fromStdString(nthreads.getValue());
    int threadCount        = (threadCountStr == "single") ? nt::threadsSingle
                             : (threadCountStr == "half") ? nt::threadsHalf
                             : (threadCountStr == "all")  ? nt::threadsAll
                                                          : threadCountStr.toInt();
    if (threadCount == 0 || (threadCount < 0 && threadCountStr != "single" &&
                             threadCountStr != "half" &&
                             threadCountStr != "all")) {
      cout << "Qualifier 'nthreads': bad input" << endl;
      exit(1);
    }
    job->setThreadCount(threadCount);
  }

  if (tileSize.isSelected()) {
    QString tileSizeStr = QString::fromStdString(tileSize.getValue());
    int maxTileSize     = (tileSizeStr == "none")     ? nt::tilesNone
                          : (tileSizeStr == "large")  ? nt::tilesLarge
                          : (tileSizeStr == "medium") ? nt::tilesMedium
                          : (tileSizeStr == "small")  ? nt::tilesSmall
                                                      : tileSizeStr.toInt();
    if (maxTileSize == 0 ||
        (maxTileSize < 0 && tileSizeStr != "none" && tileSizeStr != "large" &&
         tileSizeStr != "medium" && tileSizeStr != "small")) {
      cout << "Qualifier 'maxtilesize': bad input" << endl;
      exit(1);
    }
    job->setMaxTileSize(maxTileSize);
  }

  m_userLog->info("Threads count: " + std::to_string(job->threadCount()));
  if (job->maxTileSize() != 0)
    m_userLog->info("Render tile: " + std::to_string(job->maxTileSize()));

#ifdef _WIN32
#ifndef x64
  // Restore the floating point control word
  _controlfp_s(0, fpWord, -1);
#endif
#endif

  // tcomposer's listeners printed on the render threads, as the frames ended
  FrameCounts counts;
  counts.job = job.get();
  job->setFrameCallback(onFrame, &counts, nt::CallbackThread::render);
  nt::Status rendered = job->run();

  if (rendered.code() == nt::Code::invalidArgument ||
      rendered.code() == nt::Code::badInput) {
    cout << rendered.message() << endl;
    m_userLog->error(rendered.message());
    exit(1);
  }
  // an exception (frames that failed are counted, and end the render)
  if (!rendered.ok() &&
      (job->framesTotal() == 0 ||
       job->framesDone() + job->framesFailed() != job->framesTotal())) {
    msg = string("Untrapped exception: ") + rendered.message();
    cout << msg << endl;
    m_userLog->error(msg);
    return -1;
  }

  Sw1.stop();

  m_userLog->info(
      "Raster Allocation Peak: " +
      std::to_string(TBigMemoryManager::instance()->getAllocationPeak()) +
      " KB");
  m_userLog->info(
      "Raster Allocation Mean: " +
      std::to_string(TBigMemoryManager::instance()->getAllocationMean()) +
      " KB");

  msg = "Compositing completed in " +
        ::to_string(Sw1.getTotalTime() / 1000.0, 2) + " seconds";
  string msg2 =
      "\n" + ::to_string(Sw2.getTotalTime() / 1000.0, 2) +
      " seconds spent on loading" + "\n" +
      ::to_string(TStopWatch::global(0).getTotalTime() / 1000.0, 2) +
      " seconds spent on saving" + "\n" +
      ::to_string(TStopWatch::global(8).getTotalTime() / 1000.0, 2) +
      " seconds spent on rendering" + "\n";
  cout << msg + msg2;
  m_userLog->info(msg + msg2);
  DVGui::info(QString::fromStdString(msg));

  // as before, the exit code of a multimedia render does not count failures
  if (job->multimedia()) return 0;
  if (job->framesDone() != job->framesTotal()) return -1;
  return 0;
}
