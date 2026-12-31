#include "shell/shellexport.h"

#include "shell/shellapplication.h"

#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"

#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toutputproperties.h"
#include "trasterfx.h"

#include "tconvert.h"
#include "texception.h"
#include "tthreadmessage.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <limits>
#include <thread>

namespace fs = std::filesystem;

namespace {

// What the render calls its files; they get their names at the end. So a name
// may be one that TFilePath would take for something else (shot_03.mp4).
const wchar_t *const RenderName = L"export";
const char *const FolderName    = ".nexttoonz-export-";

// UTF-8, whatever the locale
fs::path toFs(const std::wstring &path) {
  return fs::u8path(::to_string(path));
}
fs::path toFs(const TFilePath &path) { return toFs(path.getWideString()); }
std::wstring toWide(const fs::path &path) {
  return ::to_wstring(path.u8string());
}

bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

TOutputProperties *outputOf(ToonzScene *scene) {
  return scene->getProperties()->getOutputProperties();
}

// The frames of the settings, from 1
void range(const ShellExport::Settings &settings, int count, int &from,
           int &to) {
  from = settings.isAll ? 1 : std::max(1, settings.from);
  to   = settings.isAll ? count : std::min(count, settings.to);
}

std::wstring lastPart(const TFilePath &path) {
  const std::wstring all = path.getWideString();
  return all.substr(all.find_last_of(L"/\\") + 1);
}

// "$scenefolder" of a scene that was never saved is a folder that goes with it
bool isLost(ToonzScene *scene, const TFilePath &coded) {
  return scene->isUntitled() &&
         coded.getWideString().compare(0, 12, L"$scenefolder") == 0;
}

// Of an export that ended with its program. Not one that may be going on, on
// another machine too.
void removeOldFolders(const fs::path &folder) {
  const auto old = fs::file_time_type::clock::now() - std::chrono::hours(48);
  std::vector<fs::path> gone;
  std::error_code e;
  for (fs::directory_iterator it(folder, e), end; !e && it != end;
       it.increment(e)) {
    std::error_code f;
    if (it->path().filename().u8string().compare(0, std::strlen(FolderName),
                                                 FolderName) != 0 ||
        !it->is_directory(f))
      continue;
    bool isOld = fs::last_write_time(it->path(), f) < old && !f;
    for (fs::directory_iterator in(it->path(), f), last; !f && in != last;
         in.increment(f))
      isOld = isOld && fs::last_write_time(in->path(), f) < old && !f;
    if (isOld && !f) gone.push_back(it->path());
  }
  for (const fs::path &path : gone) fs::remove_all(path, e);
}

// The form says what comes out: each frame of the scene once, as large as the
// camera, in one picture. What the Qt application's output settings have
// besides (a stretched time, two eyes) is not in it. For as long as the render
// takes them from the scene.
class PlainOutput {
  TOutputProperties *m_output;
  TRenderSettings m_had;

public:
  explicit PlainOutput(TOutputProperties *output)
      : m_output(output), m_had(output->getRenderSettings()) {
    TRenderSettings plain   = m_had;
    plain.m_timeStretchFrom = plain.m_timeStretchTo = 25;
    plain.m_stereoscopic                            = false;
    m_output->setRenderSettings(plain);
  }
  ~PlainOutput() { m_output->setRenderSettings(m_had); }
};

}  // namespace

//=============================================================================

class ShellExport::Imp {
public:
  ShellApplication &m_app;
  nt::Engine &m_engine;
  std::function<void()> m_meanwhile;
  bool m_isMeanwhile = false;

  // Asks for m_meanwhile() again and again until the first frame is done. The
  // renderer runs what is posted to the main thread between two of its steps,
  // but not the window's events.
  std::thread m_asking;
  std::atomic<bool> m_isAsking{false};
  std::shared_ptr<std::atomic<bool>> m_isAsked =
      std::make_shared<std::atomic<bool>>(false);

  State m_state = State::Preparing;
  std::unique_ptr<nt::Scene> m_scene;
  std::unique_ptr<nt::RenderJob> m_job;  // deleted before the scene
  int m_done = 0, m_total = 0;
  bool m_isEnded = false, m_isCanceled = false, m_isFull = false;
  std::wstring m_problem;
  std::vector<TFilePath> m_files;

  fs::path m_folder, m_temporary;
  std::string m_name;

  // The files' thread, once the render has ended
  std::thread m_thread;
  std::atomic<bool> m_isMoved{false};
  std::wstring m_moveProblem;  // its own until then
  std::vector<TFilePath> m_moved;

  Imp(ShellApplication &app, nt::Engine &engine)
      : m_app(app), m_engine(engine) {}

  ToonzScene *scene() const { return m_app.getCurrentScene()->getScene(); }

  bool fail(const std::wstring &problem) {
    if (m_problem.empty()) m_problem = problem;
    m_state = State::Failed;
    return false;
  }
  void removeTemporary() {
    std::error_code e;
    if (!m_temporary.empty()) fs::remove_all(m_temporary, e);
  }
  void callMeanwhile() {
    if (!m_meanwhile || m_isMeanwhile || m_isEnded) return;
    m_isMeanwhile = true;
    m_meanwhile();
    m_isMeanwhile = false;
  }
  void beginAsking();
  void endAsking() {
    m_isAsking = false;
    if (m_asking.joinable()) m_asking.join();
  }
  void remember(const Settings &settings);
  bool makeFolders(const Settings &settings);
  std::wstring whyNotWritten() const;
  void move();

  static void onPrepare(void *context, const nt::PrepareReport &report) {
    Imp *imp     = static_cast<Imp *>(context);
    imp->m_done  = report.prepared;
    imp->m_total = report.frames;
    if (!imp->m_isCanceled) imp->callMeanwhile();
  }
  static void onFrame(void *context, const nt::FrameReport &report) {
    Imp *imp        = static_cast<Imp *>(context);
    imp->m_isAsking = false;
    // (see cancel(); without a job it is being deleted, and cancelled)
    if (imp->m_isCanceled && imp->m_job) imp->m_job->cancel();
    if (report.done && !imp->m_isFull) {
      ++imp->m_done;
      return;
    }
    // with a frame missing it is of no use
    if (imp->m_isCanceled || !imp->m_problem.empty()) return;
    std::string why = report.message;
    // (what a TException without a message says)
    if (why.empty() || why == ::to_string(TException().getMessage()))
      why = ::to_string(imp->whyNotWritten());
    imp->m_problem =
        L"Frame " + std::to_wstring(report.frame) + L": " + ::to_wstring(why);
    imp->m_job->cancel();
  }
  static void onEnd(void *context, const nt::EndReport &) {
    static_cast<Imp *>(context)->m_isEnded = true;
  }
};

// As the Qt application's output settings do it, whose they are as well
void ShellExport::Imp::remember(const Settings &settings) {
  TOutputProperties *output = outputOf(scene());
  const std::wstring name =
      settings.name == scene()->getSceneName() ? L"" : settings.name;
  const TFilePath path = scene()->codeFilePath(
      settings.folder +
      TFilePath(name + L"." +
                ::to_wstring(std::string(ending(settings.format)))));
  int from, to, step;
  output->getRange(from, to, step);
  const int newFrom  = settings.isAll ? 0 : settings.from - 1,
            newTo    = settings.isAll ? -1 : settings.to - 1;
  const Settings had = ShellExport::settings(m_app);
  const bool isSame =
      had.format == settings.format && had.folder == settings.folder &&
      had.name == settings.name && had.isAll == settings.isAll &&
      (had.isAll || (had.from == settings.from && had.to == settings.to));
  if (isSame) return;
  output->setPath(path);
  output->setRange(newFrom, newTo, step);
  m_app.getCurrentScene()->setDirtyFlag(true);
}

bool ShellExport::Imp::makeFolders(const Settings &settings) {
  std::error_code e;
  m_folder = toFs(settings.folder);
  m_name   = ::to_string(settings.name);
  fs::create_directories(m_folder, e);
  if (!fs::is_directory(m_folder, e))
    return fail(L"The folder \u201c" + settings.folder.getWideString() +
                L"\u201d cannot be made.");
  removeOldFolders(m_folder);
  for (int i = 1; i < 1000; ++i) {
    const fs::path folder = m_folder / (FolderName + std::to_string(i));
    if (fs::create_directory(folder, e)) {
      m_temporary = folder;
      return true;
    }
    if (e) break;
  }
  return fail(L"There is no permission to write into the folder \u201c" +
              settings.folder.getWideString() + L"\u201d.");
}

// (the writers' own reasons do not get as far as the render's listeners)
std::wstring ShellExport::Imp::whyNotWritten() const {
  std::error_code e;
  const fs::space_info space = fs::space(m_folder, e);
  if (m_isFull || (!e && space.available < (64u << 20)))
    return L"the disk is full.";
  return L"it cannot be written.";
}

void ShellExport::Imp::beginAsking() {
  if (!m_meanwhile) return;
  m_isAsking = true;
  m_asking   = std::thread([this] {
    while (m_isAsking) {
      std::this_thread::sleep_for(std::chrono::milliseconds(8));
      // (one at a time, however long the main thread is busy)
      if (m_isAsked->exchange(true)) continue;
      std::weak_ptr<std::atomic<bool>> asked = m_isAsked;
      TThread::mainThreadDispatcher()->post([this, asked] {
        const std::shared_ptr<std::atomic<bool>> isThere = asked.lock();
        if (!isThere) return;
        if (m_isAsking) callMeanwhile();
        *isThere = false;
      });
    }
  });
}

// The other thread: all are written, and get their names
void ShellExport::Imp::move() {
  const std::string from = ::to_string(std::wstring(RenderName));
  std::vector<fs::path> files;
  std::error_code e;
  for (fs::directory_iterator it(m_temporary, e), end; !e && it != end;
       it.increment(e))
    files.push_back(it->path());
  std::sort(files.begin(), files.end());
  if (files.empty()) m_moveProblem = L"The file cannot be written.";
  for (const fs::path &file : files) {
    std::string name = file.filename().u8string();
    if (name.compare(0, from.size(), from) == 0)
      name = m_name + name.substr(from.size());
    const fs::path to = m_folder / fs::u8path(name);
    fs::rename(file, to, e);
    if (e) {
      m_moveProblem =
          L"\u201c" + ::to_wstring(name) + L"\u201d cannot be written over.";
      break;
    }
    m_moved.push_back(TFilePath(toWide(to)));
  }
  removeTemporary();
  m_isMoved = true;
}

//=============================================================================

const char *ShellExport::ending(Format format) {
  return format == Format::Mp4 ? "mp4" : format == Format::Mov ? "mov" : "png";
}

ShellExport::Settings ShellExport::settings(ShellApplication &app) {
  ToonzScene *scene         = app.getCurrentScene()->getScene();
  TOutputProperties *output = outputOf(scene);
  Settings s;
  TFilePath path = output->getPath();
  // (the name by hand: TFilePath would take shot_03 for a frame)
  std::wstring name     = lastPart(path);
  const std::size_t dot = name.rfind(L'.');
  if (dot != std::wstring::npos) {
    const std::string type = ::to_string(name.substr(dot + 1));
    for (Format format : {Format::Mov, Format::Png})
      if (type == ending(format)) s.format = format;
    name = name.substr(0, dot);
    if (!name.empty() && name.back() == L'.') name.pop_back();
  }
  s.name = isNameGood(name) ? name : scene->getSceneName();
  path   = path.getParentDir();
  if (isLost(scene, path)) path = TFilePath("+outputs");
  s.folder = scene->decodeFilePath(path);

  const int count = frameCount(app);
  int from, to, step;
  output->getRange(from, to, step);
  s.isAll = to < from || from >= count || (from <= 0 && to >= count - 1);
  s.from  = s.isAll ? 1 : from + 1;
  s.to    = s.isAll ? count : std::min(to + 1, count);
  return s;
}

int ShellExport::frameCount(ShellApplication &app) {
  return app.getCurrentScene()->getScene()->getFrameCount();
}

bool ShellExport::isNameGood(const std::wstring &name) {
  if (name.empty() || name.front() == L'.' ||
      name.find_first_of(L"/\\:*?\"<>|") != std::wstring::npos ||
      std::any_of(name.begin(), name.end(),
                  [](wchar_t c) { return c < 32 || c == 127; }) ||
      std::iswspace(name.front()) || std::iswspace(name.back()))
    return false;
  // 255 bytes is what the disks take, with the number and the ending
  return ::to_string(name).size() <= 230;
}

// What the system's H.264 encoder took on macOS 12: pictures of 16 pixels and
// more, and those with as many blocks of 16 x 16 as 8192 x 4320 has, the
// largest that the format has a level for.
bool ShellExport::isSizeGood(Format format, const TDimension &size) {
  if (format != Format::Mp4) return true;
  return size.lx >= 16 && size.ly >= 16 &&
         (long long)((size.lx + 15) / 16) * ((size.ly + 15) / 16) <= 512 * 270;
}

std::wstring ShellExport::fileName(const Settings &settings) {
  std::wstring name = settings.name;
  if (settings.format == Format::Png) {
    std::wstring number =
        std::to_wstring(settings.isAll ? 1 : std::max(1, settings.from));
    if (number.size() < 4) number.insert(0, 4 - number.size(), L'0');
    name += L"." + number;
  }
  return name + L"." + ::to_wstring(std::string(ending(settings.format)));
}

std::vector<TFilePath> ShellExport::existing(const Settings &settings) {
  std::vector<TFilePath> all;
  std::error_code e;
  const fs::path folder = toFs(settings.folder);
  if (settings.format != Format::Png) {
    const fs::path file = folder / toFs(fileName(settings));
    if (fs::exists(file, e)) all.push_back(TFilePath(toWide(file)));
    return all;
  }
  // however many digits, and whichever of the two is before them: the scene
  // says how the numbers are written
  int from, to;
  range(settings, (std::numeric_limits<int>::max)(), from, to);
  if (settings.isAll) to = settings.to;
  for (fs::directory_iterator it(folder, e), end; !e && it != end;
       it.increment(e)) {
    const std::wstring name = toWide(it->path().filename());
    const std::size_t size = settings.name.size(), last = name.size();
    if (last < size + 6 || name.compare(0, size, settings.name) != 0 ||
        name.compare(last - 4, 4, L".png") != 0 ||
        (name[size] != L'.' && name[size] != L'_'))
      continue;
    const std::wstring number = name.substr(size + 1, last - 4 - size - 1);
    if (number.size() > 8 ||
        !std::all_of(number.begin(), number.end(), isDigit))
      continue;
    const int frame = std::stoi(number);
    if (frame >= from && frame <= to)
      all.push_back(TFilePath(toWide(it->path())));
  }
  std::sort(all.begin(), all.end());
  return all;
}

//-----------------------------------------------------------------------------

ShellExport::ShellExport(ShellApplication &app, nt::Engine &engine)
    : m_imp(new Imp(app, engine)) {}

ShellExport::~ShellExport() {
  cancel();
  m_imp->endAsking();
  m_imp->m_job.reset();  // waits for its end
  m_imp->m_scene.reset();
  if (m_imp->m_thread.joinable()) m_imp->m_thread.join();
  m_imp->removeTemporary();
}

void ShellExport::setIsFull(bool isFull) { m_imp->m_isFull = isFull; }

bool ShellExport::start(const Settings &settings,
                        const std::function<void()> &meanwhile) {
  Imp &imp = *m_imp;
  int from, to;
  range(settings, frameCount(imp.m_app), from, to);
  if (from > to) return imp.fail(L"There are no frames to export.");
  if (!isNameGood(settings.name))
    return imp.fail(L"This name cannot be the name of a file.");
  if (!imp.makeFolders(settings)) return false;
  imp.remember(settings);

  const std::string path =
      (imp.m_temporary /
       (::to_string(std::wstring(RenderName)) + "." + ending(settings.format)))
          .u8string();
  nt::Status status;
  imp.m_scene.reset(
      nt::SceneAccess::adopt(&imp.m_engine, imp.scene(), &status));
  if (imp.m_scene) {
    // a picture for each frame
    const std::string frames = settings.format == Format::Png
                                   ? path.substr(0, path.size() - 4) + "..png"
                                   : path;
    imp.m_job.reset(imp.m_scene->newRenderJob(frames.c_str(), &status));
  }
  if (!imp.m_job) {
    imp.removeTemporary();
    return imp.fail(::to_wstring(std::string(status.message())));
  }
  nt::RenderJob &job = *imp.m_job;
  job.setWay(nt::RenderWay::application);
  job.setRange(from, to);
  job.setStep(1);
  job.setShrink(1);
  job.setPrecompute(Preferences::instance()->getPrecompute());
  job.setPrepareCallback(&Imp::onPrepare, &imp);
  job.setFrameCallback(&Imp::onFrame, &imp);
  job.setEndCallback(&Imp::onEnd, &imp);
  {
    TOutputProperties *output = outputOf(imp.scene());
    PlainOutput plain(output);
    // (setMultimedia() would stay with the scene)
    const int multimedia = output->getMultimediaRendering();
    output->setMultimediaRendering(0);
    imp.m_meanwhile = meanwhile;
    status          = job.start();
    output->setMultimediaRendering(multimedia);
  }
  if (!status.ok()) {
    imp.m_job.reset();
    imp.removeTemporary();
    return imp.fail(::to_wstring(std::string(status.message())));
  }
  imp.m_done  = 0;
  imp.m_state = State::Rendering;
  imp.beginAsking();
  return true;
}

ShellExport::State ShellExport::work() {
  Imp &imp = *m_imp;
  if (imp.m_state == State::Rendering && imp.m_isEnded) {
    imp.endAsking();
    imp.m_job.reset();
    imp.m_scene.reset();
    if (imp.m_problem.empty() && !imp.m_isCanceled)
      imp.m_thread = std::thread([&imp] { imp.move(); });
    else  // (as many files as there were frames)
      imp.m_thread = std::thread([&imp] {
        imp.removeTemporary();
        imp.m_isMoved = true;
      });
    imp.m_state = State::Finishing;
  }
  if (imp.m_state == State::Finishing && imp.m_isMoved) {
    imp.m_thread.join();
    imp.m_files = std::move(imp.m_moved);
    if (imp.m_problem.empty()) imp.m_problem = imp.m_moveProblem;
    imp.m_state = !imp.m_problem.empty() ? State::Failed
                  : imp.m_isCanceled     ? State::Canceled
                                         : State::Done;
  }
  return imp.m_state;
}

bool ShellExport::isOver() const { return m_imp->m_state >= State::Done; }
int ShellExport::framesDone() const { return m_imp->m_done; }
int ShellExport::framesTotal() const { return m_imp->m_total; }

// Not once the files are getting their names: that is over at once
void ShellExport::cancel() {
  if (m_imp->m_state > State::Rendering || m_imp->m_isCanceled) return;
  m_imp->m_isCanceled = true;
  // The renderer may be at its preparations below meanwhile(): stopped there
  // it would never say that it has ended. So with the first frame.
  const bool isLater =
      m_imp->m_isMeanwhile && m_imp->m_state == State::Rendering;
  if (m_imp->m_job && !isLater) m_imp->m_job->cancel();
}

std::wstring ShellExport::problem() const { return m_imp->m_problem; }
const std::vector<TFilePath> &ShellExport::files() const {
  return m_imp->m_files;
}
