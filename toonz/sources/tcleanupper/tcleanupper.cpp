// tcleanup: a shell over the engine API (step 11.2c of
// doc/nexttoonz_core_noqt.md). The command line, the render farm, -tmsg,
// tcleanup.log, the lines it prints and its exit codes are its own and as
// they were; opening the scene, the cleanup and saving the scene are the
// engine's (EngineUse::scenes, SceneOpen::noResources, nt::CleanupJob,
// Scene::save), every line the cleanup printed coming back as a report.
//
// Changed from before (decisions of 2026-11-30, the release note): without
// a stuff folder it prints why and exits with 1 (it aborted: known issue
// 34); a scene or settings file in no project prints "Couldn't find the
// project" and exits with -2 (it dereferenced a null project); the default
// cleanup palette is found (known issue 66).

#include "tnzqt.h"
#include "engine/ntcleanupjob.h"
#include "ffmpegio.h"
#include "engine/ntengine.h"
#include "engine/ntscene.h"

// TnzFarm includes
#include "tfarmcontroller.h"
#include "tglview.h"
#include "toonz/toonzglview.h"
#include "stdfx/shaderfx.h"

// TnzLib includes
#include "toonz/tlog.h"

// TnzBase includes
#include "tcli.h"

// TnzCore includes
#include "tconvert.h"
#include "tfilepath.h"
#include "tmsgcore.h"
#include "tsystem.h"

// Qt includes
#include <QApplication>
#include <QString>

#include <cstdlib>
#include <iostream>
#include <memory>
#include <string>

using namespace TCli;
using namespace std;

namespace {

bool UseRenderFarm = false;
string FarmControllerName;
int FarmControllerPort;
TFarmController *FarmController = 0;
string TaskId;

std::string utf8(const TFilePath &path) {
  return ::to_string(path.getWideString());
}

// The stuff folder is not there: why, and out (it aborted on macOS and
// Linux before: known issue 34).
void fatalError(string msg) {
#ifdef _WIN32
  msg = "Application can't start:\n" + msg;
  DVGui::error(QString::fromStdString(msg));
#else
  std::cout << msg << std::endl;
#endif
  exit(1);
}

// What the shell knows while the engine works.
struct Shell {
  TUserLogAppend *log = nullptr;
  std::string projectLine;  // "project:<name>", once the engine said it
};

// The engine's messages: the project it found, as tcleanup printed it.
void onLog(void *context, nt::LogLevel level, const char *message) {
  Shell *shell = static_cast<Shell *>(context);
  std::string m(message);
  if (level == nt::LogLevel::info && m.compare(0, 9, "project: ") == 0)
    shell->projectLine = "project:" + m.substr(9);
}

// The cleanup's reports, printed, logged and sent to the app as tcleanup
// did.
void onReport(void *context, const nt::CleanupReport &r) {
  Shell *shell = static_cast<Shell *>(context);
  switch (r.event) {
  case nt::CleanupEvent::level: {
    cout << "targetPath = " << r.target << endl;
    cout << "cleanupping " << r.level << " path=" << r.path << endl;
    std::string info = std::string("cleanupping ") + r.codedPath;
    shell->log->info(info);
    DVGui::info(QString::fromStdString(info));
    break;
  }
  case nt::CleanupEvent::frame:
    cout << "  " << r.frameId << endl;
    shell->log->info(std::string("  ") + r.text);
    break;
  case nt::CleanupEvent::skipped:
    cout << "  skipped" << endl;
    shell->log->info("  skipped");
    DVGui::info(QString("--skipped frame ") + QString::fromStdString(r.text));
    break;
  case nt::CleanupEvent::missing:
    shell->log->error(r.text);
    cout << r.text << endl;
    break;
  case nt::CleanupEvent::note:
    cout << r.text << endl;
    break;
  case nt::CleanupEvent::error:
    shell->log->error(r.text);
    cerr << "Can't make directory" << endl;
    break;
  case nt::CleanupEvent::levelDone:
    break;
  }
}

void installGraphics(void *) {
  // Saving a scene makes its icon, which can be drawn through OpenGL
  // (doc/nexttoonz_core_noqt.md, 8c).
  TGLView::install();
  ToonzGlView::install();  // toonzlib's OpenGL fallbacks (step 17.1d)
}

}  // namespace

//========================================================================
//
// main
//
// usage: tcleanup filename.tnz [-selected][-overwrite]
//
//------------------------------------------------------------------------

int main(int argc, char *argv[]) {
  // Qt behind the core's services, before anything of the core (step 20e of
  // doc/nexttoonz_core_noqt.md)
  TnzQt::installServices();

  TnzQt::disableWindowStateRestoration();
  TnzQt::stayOutOfTheDock();

  QApplication app(argc, argv);
  TnzQt::nameApplication();

  int i;
  for (i = 0; i < argc; i++)  // tmsg must be set as soon as it's possible
  {
    QString str = argv[i];
    if (str == "-tmsg") {
      TMsgCore::instance()->connectTo(argv[i + 1]);
      break;
    }
  }
  if (i == argc) TMsgCore::instance()->connectTo("");
  // the core's messages go to the farm, as before step 13c
  TMsgCore::installAsMessageSink();

  // TEnv, the stuff folder, the projects, the library and cache folders,
  // the image formats, OpenGL: the engine, as tcleanup set them up
  Shell shell;
  nt::EngineConfig config;
  config.programPath     = argv[0];
  config.use             = nt::EngineUse::scenes;
  config.log             = &onLog;
  config.logContext      = &shell;
  config.installGraphics = &installGraphics;
  // the GPU fxs' library, as before step 19e when they were in stdfx: the
  // flow paint brush declares itself as it loads (the shader fxs are
  // not declared here, as before)
  initStdFxGl();
  nt::Status status;
  std::unique_ptr<nt::Engine> engine(nt::Engine::create(config, &status));
  if (!engine) fatalError(status.message());
  // the movie formats through ffmpeg (a scene's level may be a movie),
  // which the engine does not register (step 13d of
  // doc/nexttoonz_core_noqt.md); not the audio ones, which tcleanup never had
  initFfmpegIo(FfmpegMovies);
  // the sprite sheet, which the engine's initImageIo() no longer registers
  // (step 14d)
  initSpriteSheetIo();

  TFilePath lRootDir    = TFilePath(::to_wstring(std::string(engine->stuffDir()))) + "toonzfarm";
  TFilePath logFilePath = lRootDir + "tcleanup.log";
  TUserLogAppend m_userLog(logFilePath);
  shell.log = &m_userLog;

  FilePathArgument srcName("tnzFile", "Scene file");
  SimpleQualifier selectedOnlyOption("-onlyvisible", "Selected column only");

  SimpleQualifier overwriteAllOption("-overwriteAll",
                                     "Overwrite all already cleanupped frames");
  SimpleQualifier overwriteNoPaintOption(
      "-overwriteNoPaint",
      "Overwrite only no-paint levels of already cleanupped frames");

  StringQualifier farmData("-farm data", "TFarm Controller");
  StringQualifier idq("-id n", "id");
  StringQualifier tmsg("-tmsg n", "Internal use only");
  Usage usage(argv[0]);
  usage.add(srcName + selectedOnlyOption + overwriteAllOption +
            overwriteNoPaintOption + farmData + idq + tmsg);
  if (!usage.parse(argc, argv)) exit(1);

  TaskId       = idq.getValue();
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
      FarmControllerName = fdata.substr(pos + 1);
    }
  }

  if (UseRenderFarm) {
    TFarmControllerFactory factory;
    factory.create(QString::fromStdString(FarmControllerName),
                   FarmControllerPort, &FarmController);
  }

  TFilePath fp = srcName;

  // a cleanup settings file (.cln) given instead of a scene
  bool sourceFileIsCleanupSetting = (fp.getType() == "cln");

  std::unique_ptr<nt::Scene> scene;
  std::unique_ptr<nt::CleanupJob> job;
  if (!sourceFileIsCleanupSetting) {
    scene.reset(engine->openScene(utf8(fp).c_str(), &status,
                                  nt::SceneOpen::noResources));
    if (!shell.projectLine.empty()) cout << shell.projectLine << endl;
    if (!scene) {
      if (shell.projectLine.empty()) {  // no project: it is the only way
        string err = "Couldn't find the project";
        m_userLog.error(err);
        cerr << err << endl;
        return -2;
      }
      string err = "can't read " + fp.getName();
      m_userLog.error(err);
      cerr << "can't read " << utf8(fp) << endl;
      return -3;
    }
    job.reset(scene->newCleanupJob(&status));
  } else {
    job.reset(engine->newCleanupJob(utf8(fp).c_str(), &status));
    if (!job) {
      string err = "Couldn't find the project";
      m_userLog.error(err);
      cerr << err << endl;
      return -2;
    }
    cout << "project:" << job->projectName() << endl;
  }
  if (!job) {
    cerr << status.message() << endl;
    return -1;
  }

  job->setOnlyVisible(selectedOnlyOption);
  job->setOverwriteAll(overwriteAllOption);
  job->setOverwriteNoPaint(overwriteNoPaintOption);
  job->setReportCallback(&onReport, &shell);
  status = job->run();
  if (status.code() == nt::Code::badInput) {
    // the settings file's level cannot be loaded
    cerr << status.message() << endl;
    return -3;
  }
  if (!status.ok()) {
    cerr << status.message() << endl;
    return -1;
  }
  // (a nopaint folder that cannot be made is an error since known issue 67
  // was fixed: -1 above; the job no longer stops saying ok)
  if (job->stopped()) return 0;

  // a settings file's cleanup saves no scene
  if (sourceFileIsCleanupSetting) {
    std::cout << "Cleanup from Setting file completed" << std::endl;
    return 0;
  }

  wstring wInfo  = L"updating scene " + ::to_wstring(std::string(scene->name()));
  QString qInfo_ = QString::fromStdWString(wInfo);
  string info    = qInfo_.toStdString();
  m_userLog.info(info);
  cout << "updating scene " << scene->name() << endl;
  // the scene saved over
  job.reset();
  status = scene->save(nullptr);
  if (!status.ok()) {
    wstring wErr = L"Can't save scene  " + fp.getWideName();
    QString qErr = QString::fromStdWString(wErr);
    string err   = qErr.toStdString();
    m_userLog.error(err);
    cerr << "Can't save scene" << endl;
  }

  DVGui::info("Cleanup Done.");
  return 0;
}
//------------------------------------------------------------------------
