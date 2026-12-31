#include "shell/shellimport.h"

#include "shell/shellapplication.h"

#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/tcamera.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tlevelcmd.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include "tconvert.h"
#include "timage_io.h"
#include "tlevel_io.h"
#include "tundo.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <filesystem>
#include <map>
#include <set>
#include <thread>
#include <tuple>

namespace fs = std::filesystem;

namespace {

// UTF-8, whatever the locale
fs::path toFs(const TFilePath &path) {
  return fs::u8path(::to_string(path.getWideString()));
}
TFilePath toPath(const fs::path &path) {
  return TFilePath(::to_wstring(path.u8string()));
}

std::wstring lower(std::wstring s) {
  for (wchar_t &c : s) c = std::towlower(c);
  return s;
}

bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

// The file's name, in the parts that say which sequence it is of. (TFilePath
// knows only the numbers after a dot or an underscore.)
struct Name {
  std::wstring stem, type;  // the type in small letters
  std::wstring before;      // the number, with what separates them
  std::wstring digits, letter;

  explicit Name(const TFilePath &path) {
    const std::wstring all = path.withoutParentDir().getWideString();
    const std::size_t dot  = all.rfind(L'.');
    stem                   = all.substr(0, dot);
    if (dot != std::wstring::npos) type = lower(all.substr(dot + 1));

    std::size_t end       = stem.size();
    const auto digitsFrom = [&](std::size_t e) {
      while (e > 0 && isDigit(stem[e - 1])) --e;
      return e;
    };
    // shot.0001a, only behind a separator: "plan2b" is no frame
    if (end > 1 && std::iswalpha(stem[end - 1]) && isDigit(stem[end - 2])) {
      const std::size_t from = digitsFrom(end - 1);
      if (from > 0 && (stem[from - 1] == L'.' || stem[from - 1] == L'_'))
        letter = stem.substr(--end);
    }
    const std::size_t from = digitsFrom(end);
    // (more digits are a date with a time, or some id)
    if (from == end || end - from > 8) {
      letter.clear();
      return;
    }
    digits = stem.substr(from, end - from);
    before = stem.substr(0, from);
  }

  int number() const { return std::stoi(digits); }
  bool isOfTheSame(const Name &o) const {
    return !digits.empty() && !o.digits.empty() && before == o.before &&
           type == o.type;
  }
};

bool isTypeRead(const std::wstring &type) {
  const std::vector<std::string> &all = ShellImport::types();
  return std::find(all.begin(), all.end(), ::to_string(type)) != all.end();
}

// Each file is a drawing, and not a whole level
bool isPicture(const std::wstring &type) {
  return type != L"pli" && type != L"tlv" && type != L"svg";
}

// In the order of the numbers. Of two files with the same number (1.png and
// 0001.png) the one that is written like the chosen one.
std::vector<TFilePath> inOrder(const std::vector<TFilePath> &files,
                               const TFilePath &chosen) {
  const std::size_t width = Name(chosen).digits.size();
  std::map<std::pair<int, std::wstring>, TFilePath> all;
  for (const TFilePath &file : files) {
    const Name name(file);
    TFilePath &there = all[{name.number(), lower(name.letter)}];
    if (there.isEmpty() || file == chosen ||
        (there != chosen && name.digits.size() == width))
      there = file;
  }
  std::vector<TFilePath> result;
  for (const auto &f : all) result.push_back(f.second);
  return result;
}

// As the name of a level: nothing in it that TFilePath takes for a number of a
// frame, or for the ending.
std::wstring levelName(std::wstring name) {
  for (wchar_t &c : name)
    if (c == L'.' || c == L':') c = L'-';
  const std::size_t line = name.rfind(L'_');
  if (line != std::wstring::npos && line + 1 < name.size() &&
      isDigit(name[line + 1]))
    name[line] = L'-';
  const std::size_t from = name.find_first_not_of(L" -_");
  if (from == std::wstring::npos) return L"image";
  return name.substr(from, name.find_last_not_of(L" -_") + 1 - from);
}

FILE *open(const fs::path &path, bool isNew) {
#ifdef _WIN32
  return _wfopen(path.c_str(), isNew ? L"wbx" : L"rb");
#else
  return std::fopen(path.c_str(), isNew ? "wbx" : "rb");
#endif
}

using Problem = ShellImport::Problem;

// One level: what is copied where
struct Job {
  TFilePath chosen;
  std::wstring name, type;
  std::vector<std::pair<TFilePath, TFilePath>> files;  // from, to
  std::size_t drawings = 0;                            // of the files, first
  TFilePath level;  // the path it is loaded by
  // by the other thread:
  std::vector<TFilePath> made;
  bool isBad = false;

  void remove() {
    std::error_code e;
    for (const TFilePath &file : made) fs::remove(toFs(file), e);
    made.clear();
  }
};

}  // namespace

//=============================================================================

std::wstring ShellImport::Problem::text() const {
  const std::wstring name = file.withoutParentDir().getWideString();
  std::wstring why;
  switch (reason) {
  case Kind:
    why = L"files of this kind cannot be read yet.";
    break;
  case IsFolder:
    why = L"it is a folder.";
    break;
  case CannotRead:
    why = L"it cannot be read.";
    break;
  case CannotWrite:
    why = L"it cannot be copied into the project's folder.";
    break;
  case DiskFull:
    why = L"the disk is full.";
    break;
  }
  return L"\u201c" + name + L"\u201d was not imported: " + why;
}

const std::vector<std::string> &ShellImport::types() {
  static const std::vector<std::string> all = {
      "png", "jpg", "jpeg", "tif", "tiff", "tga", "bmp",
      "exr", "sgi", "rgb",  "pli", "tlv",  "svg"};
  return all;
}

std::vector<ShellImport::Source> ShellImport::look(
    const std::vector<TFilePath> &chosen, std::vector<Problem> &problems) {
  std::vector<Source> sources;
  std::vector<std::vector<TFilePath>> together;
  std::set<TFilePath> seen;
  for (const TFilePath &file : chosen) {
    if (!seen.insert(file).second) continue;
    const Name name(file);
    std::error_code e;
    if (fs::is_directory(toFs(file), e))
      problems.push_back({file, Problem::IsFolder});
    else if (!isTypeRead(name.type))
      problems.push_back({file, Problem::Kind});
    else if (!fs::is_regular_file(toFs(file), e))
      problems.push_back({file, Problem::CannotRead});
    else {
      std::size_t i = 0;
      for (; i < sources.size(); ++i)
        if (isPicture(name.type) && name.isOfTheSame(Name(sources[i].chosen)) &&
            file.getParentDir() == sources[i].chosen.getParentDir())
          break;
      if (i == sources.size()) {
        sources.emplace_back();
        sources[i].chosen = file;
        together.emplace_back();
      }
      together[i].push_back(file);
    }
  }
  for (std::size_t i = 0; i < sources.size(); ++i) {
    Source &source = sources[i];
    const Name name(source.chosen);
    if (together[i].size() > 1) {  // these and no others
      source.frames = inOrder(together[i], source.chosen);
      source.chosen = source.frames.front();
      continue;
    }
    std::vector<TFilePath> files;
    if (isPicture(name.type) && !name.digits.empty()) {
      const TFilePath folder = source.chosen.getParentDir();
      std::error_code e;
      for (fs::directory_iterator it(toFs(folder), e), end; !e && it != end;
           it.increment(e)) {
        const TFilePath file =
            folder + TFilePath(::to_wstring(it->path().filename().u8string()));
        std::error_code e1;
        if (name.isOfTheSame(Name(file)) && it->is_regular_file(e1))
          files.push_back(file);
      }
    }
    if (files.size() > 1) files = inOrder(files, source.chosen);
    source.isToAsk = files.size() > 1;
    source.frames =
        source.isToAsk ? files : std::vector<TFilePath>{source.chosen};
  }
  return sources;
}

//=============================================================================

class ShellImport::Imp {
public:
  ShellApplication &m_app;
  std::vector<Source> m_sources;
  std::vector<Job> m_jobs;
  std::vector<Problem> m_problems;
  std::function<int()> m_check;
  int m_row = 0, m_column = 0;

  std::thread m_thread;
  std::atomic<bool> m_isCancelled{false}, m_isCopied{false};
  std::atomic<std::uint64_t> m_done{0};
  std::uint64_t m_all = 0;
  std::vector<Problem> m_copyProblems;  // the other thread's, until it is over

  Imp(ShellApplication &app, std::vector<Source> sources)
      : m_app(app), m_sources(std::move(sources)) {}

  ToonzScene *scene() const { return m_app.getCurrentScene()->getScene(); }

  void wait() {
    if (m_thread.joinable()) m_thread.join();
  }

  // Which files, and what they are called in the project
  void plan();
  bool mayStart() const;

  // The other thread
  void copyAll();
  bool copy(Job &job, const TFilePath &from, const TFilePath &to,
            std::vector<char> &buffer);

  TXshSimpleLevel *load(Job &job);
};

void ShellImport::Imp::plan() {
  // what is there already, whatever the ending: the level's palette and its
  // pli are beside it
  std::map<std::wstring, std::set<std::wstring>> taken;  // by folder
  const auto namesIn =
      [&](const TFilePath &folder) -> std::set<std::wstring> & {
    const auto found = taken.find(folder.getWideString());
    if (found != taken.end()) return found->second;
    std::set<std::wstring> &names = taken[folder.getWideString()];
    std::error_code e;
    for (fs::directory_iterator it(toFs(folder), e), end; !e && it != end;
         it.increment(e)) {
      const std::wstring file =
          lower(::to_wstring(it->path().filename().u8string()));
      names.insert(file.substr(0, file.find(L'.')));
      names.insert(lower(TFilePath(file).getWideName()));
    }
    return names;
  };
  std::set<std::wstring> inScene;
  std::vector<TXshLevel *> levels;
  scene()->getLevelSet()->listLevels(levels);
  for (TXshLevel *level : levels) inScene.insert(lower(level->getName()));

  for (const Source &source : m_sources) {
    const std::vector<TFilePath> frames =
        source.isWhole ? source.frames : std::vector<TFilePath>{source.chosen};
    if (frames.empty()) continue;
    const Name first(frames.front());
    const bool isSequence = frames.size() > 1;
    Job job;
    job.chosen = source.chosen;
    job.type   = first.type;

    std::wstring base = levelName(isSequence ? first.before : first.stem);
    if (isSequence && first.before.find_first_not_of(L" -_.") ==
                          std::wstring::npos)  // 0001.png
      base = levelName(
          source.chosen.getParentDir().withoutParentDir().getWideString());

    const int type = job.type == L"pli" || job.type == L"svg" ? PLI_XSHLEVEL
                     : job.type == L"tlv"                     ? TZP_XSHLEVEL
                                                              : OVL_XSHLEVEL;
    const TFilePath folder = scene()->decodeFilePath(
        scene()->getDefaultLevelPath(type, base).getParentDir());
    std::set<std::wstring> &names = namesIn(folder);
    job.name                      = base;
    for (int i = 2;
         names.count(lower(job.name)) || inScene.count(lower(job.name)); ++i)
      job.name = base + L"-" + std::to_wstring(i);
    names.insert(lower(job.name));
    inScene.insert(lower(job.name));

    const std::wstring ending = L"." + job.type;
    if (isSequence) {
      job.level = folder + TFilePath(job.name + L"." + ending);
      for (const TFilePath &frame : frames) {
        const Name name(frame);
        std::wstring digits = std::to_wstring(name.number());
        if (digits.size() < 4) digits.insert(0, 4 - digits.size(), L'0');
        job.files.push_back(
            {frame, folder + TFilePath(job.name + L"." + digits +
                                       lower(name.letter) + ending)});
      }
    } else {
      job.level = folder + TFilePath(job.name + ending);
      job.files.push_back({frames.front(), job.level});
    }
    job.drawings = job.files.size();

    // what is beside a drawing of Toonz
    std::error_code e;
    if (job.type == L"tlv") {
      const TFilePath palette =
          source.chosen.getParentDir() + TFilePath(first.stem + L".tpl");
      if (fs::is_regular_file(toFs(palette), e))
        job.files.push_back({palette, folder + TFilePath(job.name + L".tpl")});
    }
    if (!isPicture(job.type)) {
      const TFilePath hooks =
          TXshSimpleLevel::getExistingHookFile(source.chosen);
      if (!hooks.isEmpty())
        job.files.push_back({hooks, TXshSimpleLevel::getHookPath(job.level)});
    }
    for (const auto &file : job.files) {
      const std::uintmax_t size = fs::file_size(toFs(file.first), e);
      if (!e) m_all += size;
    }
    m_jobs.push_back(std::move(job));
  }
}

// ShellLayers::add(): the user is asked before the files are copied
bool ShellImport::Imp::mayStart() const {
  if (m_jobs.empty()) return false;
  TXsheet *xsheet = scene()->getXsheet();
  std::set<int> above;
  for (int c = m_column + 1; c < xsheet->getColumnCount(); ++c) above.insert(c);
  if (above.empty()) return true;
  if (m_jobs.size() == 1) {
    const Job &job = m_jobs.front();
    int count      = (int)job.drawings;
    if (job.type == L"pli" || job.type == L"tlv") try {
        if (TLevelP info = TLevelReaderP(job.chosen)->loadInfo())
          count = std::max(1, info->getFrameCount());
      } catch (...) {  // it is told of later
      }
    if (TLevelCmd::hasRoom(m_row, m_column, count,
                           isPicture(job.type) ? OVL_XSHLEVEL : PLI_XSHLEVEL,
                           m_app.getXsheetCmdContext()))
      return true;
  }
  return m_app.canRenumberColumns(above);
}

//-----------------------------------------------------------------------------
// The other thread

bool ShellImport::Imp::copy(Job &job, const TFilePath &from,
                            const TFilePath &to, std::vector<char> &buffer) {
  const auto fail = [&](const TFilePath &file, Problem::Reason reason) {
    m_copyProblems.push_back({file, reason});
    return false;
  };
  // Not the system's copying: the new file is to be the user's to write,
  // whatever the old one is.
  FILE *in = open(toFs(from), false);
  if (!in) return fail(from, Problem::CannotRead);
  FILE *out = open(toFs(to), true);
  if (!out) {
    const int error = errno;
    std::fclose(in);
    return fail(from,
                error == ENOSPC ? Problem::DiskFull : Problem::CannotWrite);
  }
  job.made.push_back(to);
  int error = 0;
  while (!m_isCancelled && !error) {
    const std::size_t n = std::fread(buffer.data(), 1, buffer.size(), in);
    if (n == 0) break;
    if (m_check) error = m_check();
    errno = 0;
    if (!error && std::fwrite(buffer.data(), 1, n, out) != n)
      error = errno ? errno : EIO;
    m_done += n;
  }
  const bool isRead = !std::ferror(in);
  std::fclose(in);
  errno = 0;
  if (std::fclose(out) != 0 && !error) error = errno ? errno : EIO;
  if (error)
    return fail(from,
                error == ENOSPC ? Problem::DiskFull : Problem::CannotWrite);
  if (!isRead) return fail(from, Problem::CannotRead);
  return !m_isCancelled;
}

void ShellImport::Imp::copyAll() {
  std::vector<char> buffer(1 << 20);
  bool isFull = false;
  for (Job &job : m_jobs) {
    for (std::size_t i = 0; i < job.files.size() && !job.isBad; ++i) {
      const auto &file = job.files[i];
      std::error_code e;
      fs::create_directories(toFs(file.second.getParentDir()), e);
      if (isFull) {
        m_copyProblems.push_back({job.chosen, Problem::DiskFull});
        job.isBad = true;
      } else if (!copy(job, file.first, file.second, buffer)) {
        job.isBad = true;
        isFull    = !m_copyProblems.empty() &&
                    m_copyProblems.back().reason == Problem::DiskFull;
      } else if (isPicture(job.type)) {
        // a picture that cannot be read would be an empty cell
        bool isGood = false;
        try {
          const TImageInfo *info = TImageReaderP(file.second)->getImageInfo();
          isGood                 = info && info->m_lx > 0 && info->m_ly > 0;
        } catch (...) {
        }
        if (!isGood) {
          m_copyProblems.push_back({file.first, Problem::CannotRead});
          job.isBad = true;
        }
      }
    }
    if (job.isBad) job.remove();
    if (m_isCancelled) break;
  }
  m_isCopied = true;
}

//-----------------------------------------------------------------------------

// Null: it cannot be read
TXshSimpleLevel *ShellImport::Imp::load(Job &job) {
  if (job.type == L"svg")  // written beside it as it is loaded
    job.made.push_back(job.level.withType("pli"));
  TXshLevel *level = nullptr;
  try {
    level = scene()->loadLevel(job.level, nullptr, job.name);
  } catch (...) {
  }
  if (level && level->getSimpleLevel() &&
      level->getSimpleLevel()->getFrameCount() > 0) {
    if (job.type == L"svg") {
      std::error_code e;
      fs::remove(toFs(job.level), e);
    }
    return level->getSimpleLevel();
  }
  if (level) scene()->getLevelSet()->removeLevel(level);
  return nullptr;
}

//=============================================================================

ShellImport::ShellImport(ShellApplication &app, std::vector<Source> sources)
    : m_imp(new Imp(app, std::move(sources))) {}

ShellImport::~ShellImport() { cancel(); }

void ShellImport::setCheck(std::function<int()> check) {
  m_imp->m_check = std::move(check);
}

bool ShellImport::start() {
  const TXsheetCmdContext &ctx = m_imp->m_app.getXsheetCmdContext();
  m_imp->m_row                 = ctx.frame->getFrame();
  m_imp->m_column              = ctx.column->getColumnIndex();
  m_imp->plan();
  if (!m_imp->mayStart()) {
    m_imp->m_jobs.clear();
    return false;
  }
  m_imp->m_thread = std::thread([this] { m_imp->copyAll(); });
  return true;
}

double ShellImport::progress() const {
  if (m_imp->m_isCopied) return 1;
  if (m_imp->m_all == 0) return 0;
  return std::min(1.0, double(m_imp->m_done) / m_imp->m_all);
}

bool ShellImport::isCopied() const { return m_imp->m_isCopied; }

void ShellImport::cancel() {
  m_imp->m_isCancelled = true;
  m_imp->wait();
  for (Job &job : m_imp->m_jobs) job.remove();
  m_imp->m_jobs.clear();
}

const std::vector<ShellImport::Problem> &ShellImport::problems() const {
  return m_imp->m_problems;
}

TCmdResult ShellImport::finish() {
  m_imp->wait();
  m_imp->m_problems            = m_imp->m_copyProblems;
  const TXsheetCmdContext &ctx = m_imp->m_app.getXsheetCmdContext();
  ToonzScene *scene            = m_imp->scene();
  int column                   = m_imp->m_column;
  int count                    = 0;
  std::vector<Job> jobs        = std::move(m_imp->m_jobs);
  m_imp->m_jobs.clear();

  TUndoManager::manager()->beginBlock();
  for (Job &job : jobs) {
    if (job.isBad) continue;
    TXshSimpleLevel *level = m_imp->load(job);
    if (!level) {
      m_imp->m_problems.push_back({job.chosen, Problem::CannotRead});
      job.remove();
      continue;
    }
    if (isPicture(job.type)) {
      // a pixel of it is one of the camera, whatever the file says
      LevelProperties *properties = level->getProperties();
      properties->setDpiPolicy(LevelProperties::DP_CustomDpi);
      properties->setDpi(scene->getCurrentCamera()->getDpi());
    }
    if (count == 0) ctx.column->setColumnIndex(column);
    TLevelCmd::placeLoadedLevel(level, true,
                                scene->getLevelSet()->getDefaultFolder(),
                                m_imp->m_row, column, {}, ctx);
    ++count;
  }
  TUndoManager::manager()->endBlock();
  if (count == 0) return TCmdResult::nothing();
  ctx.scene->notifySceneChanged();
  ctx.scene->notifyCastChange();
  ctx.xsheet->notifyXsheetChanged();
  if (ctx.currentImageChanged) ctx.currentImageChanged();
  return TCmdResult::ok();
}
