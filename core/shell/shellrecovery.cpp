#include "shell/shellrecovery.h"

#include "shell/shellapplication.h"
#include "shell/shelldocument.h"

#include "canvas/tcanvaspart.h"

#include "toonz/cleanupparameters.h"
#include "toonz/fullcolorpalette.h"
#include "toonz/hook.h"
#include "toonz/imagechanges.h"
#include "toonz/imagemanager.h"
#include "toonz/levelproperties.h"
#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tproject.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

#include "tcodec.h"
#include "tconvert.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "trasterimage.h"
#include "tstream.h"
#include "tsystem.h"
#include "ttoonzimage.h"
#include "ttranslatabletext.h"
#include "tvectorimage.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <pthread.h>
#endif

namespace fs = std::filesystem;

namespace {

const char *const ListName = "recovery.xml";
const char *const LockName = "lock";
// drawings that wait to be written, each a copy in memory
const int MaxWaiting = 2;

double now() {
  return std::chrono::duration<double>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

// UTF-8, whatever the locale
fs::path toFs(const TFilePath &path) {
  return fs::u8path(::to_string(path.getWideString()));
}
TFilePath toPath(const fs::path &path) {
  return TFilePath(::to_wstring(path.u8string()));
}

//-----------------------------------------------------------------------------

// Whose copy it is: held for as long as the program is there, however it ends.
class FolderLock {
public:
  FolderLock() {}
  FolderLock(const FolderLock &)            = delete;
  FolderLock &operator=(const FolderLock &) = delete;
  ~FolderLock() { release(); }

#ifdef _WIN32
  bool take(const fs::path &folder) {
    m_file = CreateFileW((folder / LockName).c_str(), GENERIC_WRITE, 0, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    return m_file != INVALID_HANDLE_VALUE;
  }
  void release() {
    if (m_file != INVALID_HANDLE_VALUE) CloseHandle(m_file);
    m_file = INVALID_HANDLE_VALUE;
  }

private:
  HANDLE m_file = INVALID_HANDLE_VALUE;
#else
  bool take(const fs::path &folder) {
    m_file = ::open((folder / LockName).c_str(),
                    O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (m_file >= 0 && ::flock(m_file, LOCK_EX | LOCK_NB) == 0) return true;
    release();
    return false;
  }
  void release() {
    if (m_file >= 0) ::close(m_file);
    m_file = -1;
  }

private:
  int m_file = -1;
#endif
};

// A copy on disk, with its lock
struct Folder {
  fs::path path;
  FolderLock lock;

  void remove() {
    lock.release();
    std::error_code e;
    fs::remove_all(path, e);
  }
};

//-----------------------------------------------------------------------------

void writeFile(const fs::path &path, const void *head, std::size_t headSize,
               const void *data, std::size_t size) {
#ifdef _WIN32
  FILE *f = _wfopen(path.c_str(), L"wb");
#else
  FILE *f = std::fopen(path.c_str(), "wb");
#endif
  bool ok = f && std::fwrite(head, 1, headSize, f) == headSize &&
            std::fwrite(data, 1, size, f) == size && std::fflush(f) == 0;
#ifndef _WIN32
  ok = ok && ::fsync(::fileno(f)) == 0;
#endif
  if (f) ok = std::fclose(f) == 0 && ok;
  if (!ok) throw TSystemException(toPath(path), "The file cannot be written.");
}

void writeFile(const fs::path &path, const std::string &text) {
  writeFile(path, nullptr, 0, text.data(), text.size());
}

std::string readFile(const fs::path &path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) throw TSystemException(toPath(path), "The file cannot be read.");
  return std::string(std::istreambuf_iterator<char>(f), {});
}

std::uint64_t hashOf(const std::string &s) {
  return canvasHash(s.data(), s.size());
}

//-----------------------------------------------------------------------------

// An image of pixels, as it is in memory: all its values are kept, whatever
// the level's own format would make of them. Only ever read by the program
// that wrote it, or one of the same kind of machine.
struct RasterHead {
  char magic[8] = {'N', 'T', 'R', 'E', 'C', '0', '0', '1'};
  enum Pixels : std::int32_t { None, CM32, RGBM32, RGBM64, RGBMF, GR8, GR16 };
  std::int32_t pixels = None, pixelSize = 0, lx = 0, ly = 0;
  std::int32_t savebox[4] = {}, offset[2] = {};
  std::int32_t subsampling = 1, isScanBW = 0, isOpaque = 0, unused = 0;
  double dpi[2] = {};
};

RasterHead::Pixels pixelsOf(const TRasterP &ras) {
  if (TRasterCM32P(ras)) return RasterHead::CM32;
  if (TRaster32P(ras)) return RasterHead::RGBM32;
  if (TRaster64P(ras)) return RasterHead::RGBM64;
  if (TRasterFP(ras)) return RasterHead::RGBMF;
  if (TRasterGR8P(ras)) return RasterHead::GR8;
  if (TRasterGR16P(ras)) return RasterHead::GR16;
  return RasterHead::None;
}

TRasterP makeRaster(const RasterHead &h) {
  switch (h.pixels) {
  case RasterHead::CM32:
    return TRasterCM32P(h.lx, h.ly);
  case RasterHead::RGBM32:
    return TRaster32P(h.lx, h.ly);
  case RasterHead::RGBM64:
    return TRaster64P(h.lx, h.ly);
  case RasterHead::RGBMF:
    return TRasterFP(h.lx, h.ly);
  case RasterHead::GR8:
    return TRasterGR8P(h.lx, h.ly);
  case RasterHead::GR16:
    return TRasterGR16P(h.lx, h.ly);
  default:
    return TRasterP();
  }
}

// What the main thread hands over for one drawing
struct DrawingCopy {
  TVectorImageP vector;
  RasterHead head;
  TRasterGR8P bytes;  // the rows, one after the other
};

bool copyDrawing(DrawingCopy &copy, const TImageP &image,
                 const TPaletteP &palette) {
  if (TVectorImageP vi = image) {
    copy.vector = vi->clone();
    copy.vector->setPalette(palette.getPointer());
    return true;
  }
  TRasterP ras;
  RasterHead &h = copy.head;
  TRect box;
  TPoint offset;
  if (TToonzImageP ti = image) {
    ras = ti->getCMapped();
    box = ti->getSavebox(), offset = ti->getOffset();
    ti->getDpi(h.dpi[0], h.dpi[1]);
    h.subsampling = ti->getSubsampling();
  } else if (TRasterImageP ri = image) {
    ras = ri->getRaster();
    box = ri->getSavebox(), offset = ri->getOffset();
    ri->getDpi(h.dpi[0], h.dpi[1]);
    h.subsampling = ri->getSubsampling();
    h.isScanBW    = ri->isScanBW();
    h.isOpaque    = ri->isOpaque();
  }
  if (!ras) return false;  // (meshes: nothing here changes them)
  h.pixels = pixelsOf(ras);
  if (h.pixels == RasterHead::None) return false;
  h.pixelSize = ras->getPixelSize(), h.lx = ras->getLx(), h.ly = ras->getLy();
  h.savebox[0] = box.x0, h.savebox[1] = box.y0;
  h.savebox[2] = box.x1, h.savebox[3] = box.y1;
  h.offset[0] = offset.x, h.offset[1] = offset.y;
  const int row = h.lx * h.pixelSize;
  copy.bytes    = TRasterGR8P(row, h.ly);
  ras->lock();
  copy.bytes->lock();
  for (int y = 0; y < h.ly; ++y)
    std::memcpy(copy.bytes->getRawData(0, y), ras->getRawData(0, y), row);
  copy.bytes->unlock();
  ras->unlock();
  return true;
}

TImageP readDrawing(const fs::path &path) {
  if (path.extension() == ".pli") {
    TLevelReaderP reader(toPath(path));
    TLevelP level = reader->loadInfo();
    if (level->getFrameCount() == 0) return TImageP();
    return reader->getFrameReader(level->begin()->first)->load();
  }
  const std::string data = readFile(path);
  RasterHead h;
  const RasterHead expected;
  if (data.size() <= sizeof h) return TImageP();
  std::memcpy(&h, data.data(), sizeof h);
  if (std::memcmp(h.magic, expected.magic, sizeof h.magic) != 0 || h.lx <= 0 ||
      h.ly <= 0)
    return TImageP();
  TRasterP ras = makeRaster(h);
  if (!ras || ras->getPixelSize() != h.pixelSize) return TImageP();
  const int row = h.lx * h.pixelSize;
  TRasterP bytes(TRasterGR8P(row, h.ly));
  TRasterCodecLz4 codec("LZ4", false);
  if (!codec.decompress(reinterpret_cast<const UCHAR *>(data.data()) + sizeof h,
                        TINT32(data.size() - sizeof h), bytes, true))
    return TImageP();
  for (int y = 0; y < h.ly; ++y)
    std::memcpy(ras->getRawData(0, y), bytes->getRawData(0, y), row);

  const TRect box(h.savebox[0], h.savebox[1], h.savebox[2], h.savebox[3]);
  const TPoint offset(h.offset[0], h.offset[1]);
  if (h.pixels == RasterHead::CM32) {
    TToonzImageP ti(TRasterCM32P(ras), box);
    ti->setDpi(h.dpi[0], h.dpi[1]);
    ti->setOffset(offset);
    return ti;
  }
  TRasterImageP ri(ras);
  ri->setSavebox(box);
  ri->setDpi(h.dpi[0], h.dpi[1]);
  ri->setOffset(offset);
  ri->setScanBWFlag(h.isScanBW != 0);
  ri->setOpaqueFlag(h.isOpaque != 0);
  return ri;
}

//-----------------------------------------------------------------------------

struct FrameEntry {
  TFrameId fid;
  TFrameId onDisk;      // where the level's own file has it, or empty
  bool isCopy = false;  // it changed, or is not in the file
};

struct LevelEntry {
  int id = 0;
  std::wstring name;
  std::string palette, hooks;  // files' contents, or empty
  TPointD dpi;                 // what the level's file would tell
  TDimension res;
  int bpp       = 0;
  bool hasAlpha = false;
  std::string file;  // which state of the level's file onDisk is about
  std::vector<FrameEntry> frames;
};

// What the main thread hands over in the end
struct SceneCopy {
  std::wstring name;
  TFilePath path, project;  // no path: never saved
  std::time_t time = 0;
  TOMemoryStream contents;
  std::vector<LevelEntry> levels;
  SceneCopy(const TFilePath &p) : contents(p) {}
};

std::string stampOf(const TFilePath &path) {
  std::error_code e;
  const fs::path p = toFs(path);
  if (!fs::is_regular_file(p, e)) return "";
  const auto size = fs::file_size(p, e);
  if (e) return "";
  const auto time =
      std::int64_t(fs::last_write_time(p, e).time_since_epoch().count());
  return e ? "" : std::to_string(size) + "_" + std::to_string(time);
}

void writeFrame(TOStream &os, const char *tag, const TFrameId &fid) {
  os.child(tag) << fid.getNumber() << fid.getLetterW() << fid.getZeroPadding()
                << int(fid.getStartSeqInd());
}

TFrameId readFrame(TIStream &is) {
  int number, padding, separator;
  std::wstring letter;
  is >> number >> letter >> padding >> separator;
  return TFrameId(number, letter, padding, char(separator));
}

//-----------------------------------------------------------------------------

// The list of what belongs to a copy, as it is read back
struct List {
  std::wstring name;
  TFilePath path, project;
  std::time_t time = 0;
  std::string contents;
  struct Frame {
    FrameEntry entry;
    std::string file;
  };
  struct Level {
    LevelEntry entry;
    std::string palette, hooks;
    std::vector<Frame> frames;
  };
  std::vector<Level> levels;
};

std::string textOf(const List &list) {
  TOMemoryStream stream;
  TOStream &os = stream;
  os.setFullPrecision(true);
  os.openChild("recovery");
  os.child("version") << 1;
  os.child("name") << list.name;
  os.child("path") << list.path;
  os.child("project") << list.project;
  os.child("contents") << list.contents;
  for (const List::Level &l : list.levels) {
    os.openChild("level");
    os.child("name") << l.entry.name;
    os.child("palette") << l.palette;
    os.child("hooks") << l.hooks;
    os.child("file") << l.entry.file;
    os.child("images") << l.entry.dpi.x << l.entry.dpi.y << l.entry.res.lx
                       << l.entry.res.ly << l.entry.bpp
                       << int(l.entry.hasAlpha);
    for (const List::Frame &f : l.frames) {
      os.openChild("frame");
      writeFrame(os, "id", f.entry.fid);
      if (!f.file.empty()) os.child("copy") << f.file;
      if (!f.entry.onDisk.isEmptyFrame())
        writeFrame(os, "onDisk", f.entry.onDisk);
      os.closeChild();
    }
    os.closeChild();
  }
  os.closeChild();
  return stream.text();
}

// Every name in it is of a file in the same folder: it is not trusted
std::string fileName(TIStream &is) {
  std::string s;
  is >> s;
  if (s.find_first_of("/\\:") != std::string::npos || s == "..")
    throw TException("Bad name in a recovery copy");
  return s;
}

List readList(const fs::path &folder) {
  const fs::path path = folder / ListName;
  List list;
  TIStream is(toPath(path));
  std::string tag;
  if (!is || !is.openChild(tag) || tag != "recovery")
    throw TException("Bad recovery copy");
  int version = 0;
  while (is.openChild(tag)) {
    if (tag == "version") {
      is >> version;
      if (version != 1) throw TException("Unknown recovery copy");
    } else if (tag == "name")
      is >> list.name;
    else if (tag == "path")
      is >> list.path;
    else if (tag == "project")
      is >> list.project;
    else if (tag == "contents")
      list.contents = fileName(is);
    else if (tag == "level") {
      List::Level l;
      while (is.openChild(tag)) {
        int alpha = 0;
        if (tag == "name")
          is >> l.entry.name;
        else if (tag == "palette")
          l.palette = fileName(is);
        else if (tag == "hooks")
          l.hooks = fileName(is);
        else if (tag == "file")
          is >> l.entry.file;
        else if (tag == "images") {
          is >> l.entry.dpi.x >> l.entry.dpi.y >> l.entry.res.lx >>
              l.entry.res.ly >> l.entry.bpp >> alpha;
          l.entry.hasAlpha = alpha != 0;
        } else if (tag == "frame") {
          List::Frame f;
          f.entry.onDisk = TFrameId(TFrameId::EMPTY_FRAME);
          while (is.openChild(tag)) {
            if (tag == "id")
              f.entry.fid = readFrame(is);
            else if (tag == "copy")
              f.file = fileName(is);
            else if (tag == "onDisk")
              f.entry.onDisk = readFrame(is);
            is.closeChild();
          }
          l.frames.push_back(f);
        }
        is.closeChild();
      }
      list.levels.push_back(l);
    }
    is.closeChild();
  }
  if (!version || list.contents.empty())
    throw TException("Incomplete recovery copy");
  std::error_code e;
  // the clock of files is another one
  const auto age =
      fs::file_time_type::clock::now() - fs::last_write_time(path, e);
  list.time = std::time(nullptr) -
              std::chrono::duration_cast<std::chrono::seconds>(age).count();
  return list;
}

//-----------------------------------------------------------------------------

// Everything of the disk's. Only on the writing thread.
class Writer {
public:
  std::atomic<int> m_lists{0}, m_drawings{0};

  explicit Writer(const fs::path &base) : m_base(base) {}

  // After a failure the copy that is there stays as it is, until all of a later
  // one is written
  void drawing(int level, const TFrameId &fid, const DrawingCopy &copy) {
    const bool wasComplete = m_isComplete;
    m_isComplete           = false;
    write(m_written[{level, fid}], copy);
    m_isComplete = wasComplete;
  }

  void scene(SceneCopy &copy) {
    if (m_isComplete) write(copy);
    m_isComplete = true;
  }

  void keep(std::unique_ptr<Folder> previous) {
    m_previous.push_back(std::move(previous));
  }
  void dropPrevious() {
    for (const auto &p : m_previous) p->remove();
    m_previous.clear();
  }

  void forget() {
    dropPrevious();
    if (m_folder) m_folder->remove();
    m_folder.reset();
    m_written.clear();
    m_texts.clear();
    m_list.clear();
    m_isComplete = true;
  }

private:
  struct Written {
    std::string file;
    std::uint64_t hash = 0;
  };
  fs::path m_base;
  std::unique_ptr<Folder> m_folder;
  std::vector<std::unique_ptr<Folder>> m_previous;
  std::map<std::pair<int, TFrameId>, Written> m_written;
  std::map<std::uint64_t, std::string> m_texts;  // by what is in them
  std::string m_list;
  bool m_isComplete = true;  // every drawing since the last scene is written
  int m_count       = 0;

  // Not the last of the disk, which the user's own files need; and the writer
  // of .pli files does not say when there is no room
  void checkSpace() {
    if (fs::space(folder()).available < std::uintmax_t(256) << 20)
      throw TException("There is not enough free space on the disk.");
  }

  void write(Written &w, const DrawingCopy &copy) {
    checkSpace();
    if (copy.vector) {
      // what a level's file would have, for that is how it comes back
      const fs::path temp = folder() / "new.pli";
      std::error_code e;
      fs::remove(temp, e);
      {
        TLevelWriterP writer(toPath(temp));
        writer->getFrameWriter(TFrameId(1))
            ->save(TImageP(copy.vector.getPointer()));
      }  // (it is written as the writer goes)
      const std::string data = readFile(temp);
      fs::remove(temp, e);
      const std::uint64_t hash = hashOf(data);
      if (w.hash == hash && !w.file.empty()) return;
      const std::string name = newName("d", ".pli");
      writeFile(folder() / name, data);
      w = {name, hash};
    } else {
      const TRasterGR8P &bytes = copy.bytes;
      const std::uint64_t hash = canvasHash(
          bytes->getRawData(), std::size_t(bytes->getLx()) * bytes->getLy(),
          canvasHash(&copy.head, sizeof copy.head));
      if (w.hash == hash && !w.file.empty()) return;
      TRasterCodecLz4 codec("LZ4", false);
      TINT32 size         = 0;
      TRasterP compressed = codec.compress(bytes, 1, size);
      if (!compressed) throw TException("Not enough memory");
      const std::string name = newName("d", ".raw");
      writeFile(folder() / name, &copy.head, sizeof copy.head,
                compressed->getRawData(), size);
      w = {name, hash};
    }
    ++m_drawings;
  }

  void write(SceneCopy &copy) {
    checkSpace();
    List list;
    list.name = copy.name, list.path = copy.path, list.project = copy.project;
    list.contents = text(copy.contents.text(), ".tnz");
    std::map<std::pair<int, TFrameId>, Written> used;
    for (const LevelEntry &l : copy.levels) {
      List::Level level;
      level.entry = l;
      if (!l.palette.empty()) level.palette = text(l.palette, ".tpl");
      if (!l.hooks.empty()) level.hooks = text(l.hooks, ".xml");
      for (const FrameEntry &f : l.frames) {
        List::Frame frame{f, ""};
        if (f.isCopy) {
          const auto it = m_written.find({l.id, f.fid});
          if (it != m_written.end()) {
            frame.file = it->second.file;
            used.insert(*it);
          }
        }
        level.frames.push_back(frame);
      }
      list.levels.push_back(level);
    }
    const std::string text = textOf(list);
    m_written.swap(used);
    if (text != m_list) {
      writeFile(folder() / "new.xml", text);
      fs::rename(folder() / "new.xml", folder() / ListName);
      m_list = text;
      ++m_lists;
    }
    removeOthers(list);
    // what this one was opened from is not needed any more
    dropPrevious();
  }

  std::string newName(const char *kind, const char *type) {
    return kind + std::to_string(++m_count) + type;
  }

  const fs::path &folder() {
    if (m_folder) return m_folder->path;
    fs::create_directories(m_base);
    const std::string stem = std::to_string(std::time(nullptr));
    std::unique_ptr<Folder> f(new Folder);
    for (int i = 0;; ++i) {
      f->path = m_base / (stem + "_" + std::to_string(i));
      if (fs::create_directory(f->path)) break;
    }
    if (!f->lock.take(f->path))
      throw TSystemException(toPath(f->path), "The folder cannot be locked.");
    m_folder = std::move(f);
    return m_folder->path;
  }

  std::string text(const std::string &s, const char *type) {
    std::string &name = m_texts[hashOf(s + type)];
    if (name.empty()) {
      const std::string file = newName("t", type);
      writeFile(folder() / file, s);
      name = file;
    }
    return name;
  }

  void removeOthers(const List &list) {
    std::set<std::string> names = {ListName, LockName, list.contents};
    for (const List::Level &l : list.levels) {
      names.insert(l.palette), names.insert(l.hooks);
      for (const List::Frame &f : l.frames) names.insert(f.file);
    }
    std::error_code e;
    for (const auto &entry : fs::directory_iterator(folder(), e))
      if (!names.count(entry.path().filename().string()))
        fs::remove(entry.path(), e);
    for (auto it = m_texts.begin(); it != m_texts.end();)
      it = names.count(it->second) ? std::next(it) : m_texts.erase(it);
  }
};

//-----------------------------------------------------------------------------

// One thing after the other on a thread of its own. What was copied belongs to
// the objects of the main thread and goes there: dropDone().
class WritingThread {
public:
  typedef std::function<void()> Job;

  ~WritingThread() {
    if (!m_thread.joinable()) return;
    {
      std::lock_guard<std::mutex> l(m_mutex);
      m_isEnding = true;
    }
    m_changed.notify_all();
    m_thread.join();
  }
  void add(Job job) {
    if (!m_thread.joinable()) m_thread = std::thread([this] { run(); });
    {
      std::lock_guard<std::mutex> l(m_mutex);
      m_jobs.push_back(std::move(job));
    }
    m_changed.notify_all();
  }
  int waiting() const {
    std::lock_guard<std::mutex> l(m_mutex);
    return int(m_jobs.size());
  }
  void finish() {
    std::unique_lock<std::mutex> l(m_mutex);
    m_changed.wait(l, [this] { return m_jobs.empty(); });
  }
  void dropDone() {
    std::vector<Job> done;
    std::lock_guard<std::mutex> l(m_mutex);
    done.swap(m_done);
  }
  // of the first job that failed since
  std::wstring takeError() {
    std::lock_guard<std::mutex> l(m_mutex);
    std::wstring e;
    e.swap(m_error);
    return e;
  }

private:
  mutable std::mutex m_mutex;
  std::condition_variable m_changed;
  std::deque<Job> m_jobs;  // the first is being done
  std::vector<Job> m_done;
  std::wstring m_error;
  bool m_isEnding = false;
  std::thread m_thread;

  void run() {
#ifdef __APPLE__
    pthread_setname_np("recovery copy");
    pthread_set_qos_class_self_np(QOS_CLASS_UTILITY, 0);
#endif
    std::unique_lock<std::mutex> l(m_mutex);
    for (;;) {
      m_changed.wait(l, [this] { return m_isEnding || !m_jobs.empty(); });
      if (m_jobs.empty()) return;
      const Job &job = m_jobs.front();  // (a deque's do not move)
      l.unlock();
      std::wstring error;
      try {
        job();
      } catch (const TException &e) {
        error = e.getMessage();
      } catch (const std::exception &e) {
        error = ::to_wstring(e.what());
      } catch (...) {
        error = L"?";
      }
      l.lock();
      if (m_error.empty()) m_error = error;
      m_done.push_back(std::move(m_jobs.front()));
      m_jobs.pop_front();
      m_changed.notify_all();
    }
  }
};

std::string textOf(TPersist &object, const char *tag) {
  TOMemoryStream stream;
  TOStream &os = stream;
  os.openChild(tag);
  object.saveData(os);
  os.closeChild();
  return stream.text();
}

std::string hooksOf(TXshSimpleLevel *level) {
  HookSet *hooks = level->getHookSet();
  if (!hooks || hooks->getHookCount() == 0) return "";
  TOMemoryStream stream;
  TOStream &os = stream;
  os.openChild("hooks");
  hooks->saveData(os);
  os.closeChild();
  return stream.text();
}

bool isChanged(TXshSimpleLevel *level) {
  return level->getProperties()->getDirtyFlag() ||
         (level->getPalette() && level->getPalette()->getDirtyFlag());
}

bool isChanged(TXshSimpleLevel *level, const TFrameId &fid) {
  return ImageManager::instance()->isModified(level->getImageId(fid));
}

std::vector<TXshSimpleLevel *> changedLevels(ToonzScene *scene) {
  std::vector<TXshSimpleLevel *> levels;
  TLevelSet *set = scene->getLevelSet();
  for (int i = 0; i < set->getLevelCount(); ++i)
    if (TXshSimpleLevel *sl = set->getLevel(i)->getSimpleLevel())
      if (isChanged(sl)) levels.push_back(sl);
  return levels;
}

}  // namespace

//-----------------------------------------------------------------------------

class ShellRecovery::Imp final : public ImageChanges::Listener {
public:
  typedef std::pair<const TXshSimpleLevel *, TFrameId> Drawing;

  ShellApplication &m_app;
  ShellDocument &m_document;
  const fs::path m_base;
  const std::thread::id m_mainThread = std::this_thread::get_id();
  Writer m_writer;  // (outlives the thread)
  WritingThread m_thread;
  double m_delay = -1;  // the preferences'

  double m_changedAt = -1;  // the first change that is not copied; or none
  bool m_isCopying = false, m_isErrorTold = false;
  std::set<Drawing> m_copied;   // since this copy was begun
  std::vector<Drawing> m_left;  // to be copied, the next one last
  std::map<const TXshSimpleLevel *, int> m_ids;
  // the thread's own, one for each level and copy
  std::map<const TXshSimpleLevel *, TPaletteP> m_palettes;
  int m_sceneListener, m_xsheetListener, m_levelListener, m_paletteListener;

  Imp(ShellApplication &app, ShellDocument &document, const TFilePath &folder)
      : m_app(app)
      , m_document(document)
      , m_base(toFs(folder))
      , m_writer(m_base) {
    m_sceneListener = m_app.getCurrentScene()->addListener(
        [this](const TSceneHandleCore::Notification &n) {
          if (n.event == TSceneHandleCore::Event::SceneChanged ||
              n.event == TSceneHandleCore::Event::CastChanged ||
              n.event == TSceneHandleCore::Event::NameSceneChanged)
            changed();
        });
    m_xsheetListener = m_app.getCurrentXsheet()->addListener(
        [this](TXsheetHandleCore::Event e, int) {
          if (e != TXsheetHandleCore::Event::XsheetSwitched &&
              e != TXsheetHandleCore::Event::ZoomScaleChanged)
            changed();
        });
    m_levelListener = m_app.getCurrentLevel()->addListener(
        [this](TXshLevelHandleCore::Event e, TXshLevel *) {
          if (e != TXshLevelHandleCore::Event::XshLevelSwitched) changed();
        });
    m_paletteListener =
        m_app.getPaletteController()->getCurrentLevelPalette()->addListener(
            [this](TPaletteHandleCore::Event e, bool) {
              if (e != TPaletteHandleCore::Event::PaletteSwitched &&
                  e != TPaletteHandleCore::Event::ColorStyleSwitched &&
                  e != TPaletteHandleCore::Event::BroadcastColorStyleSwitched)
                changed();
            });
    ImageChanges::addListener(this);
    m_document.setSettledListener([this] { forget(); });
  }
  ~Imp() {
    m_document.setSettledListener(nullptr);
    ImageChanges::removeListener(this);
    m_app.getPaletteController()->getCurrentLevelPalette()->removeListener(
        m_paletteListener);
    m_app.getCurrentLevel()->removeListener(m_levelListener);
    m_app.getCurrentXsheet()->removeListener(m_xsheetListener);
    m_app.getCurrentScene()->removeListener(m_sceneListener);
    m_thread.finish();
    m_thread.dropDone();
  }

  ToonzScene *scene() const { return m_app.getCurrentScene()->getScene(); }

  void changed() {
    if (m_changedAt < 0) m_changedAt = now();
  }
  // (also from threads that draw, of which none change a level)
  void onLevelFrameChanged(const TXshSimpleLevel *level,
                           const TFrameId &fid) override {
    if (std::this_thread::get_id() != m_mainThread) return;
    changed();
    m_copied.erase({level, fid});
  }
  void onXsheetChanged(const TXsheet *) override {}

  double work();

  // The scene is saved, or not wanted
  void forget() {
    m_changedAt = -1;
    m_isCopying = false;
    m_copied.clear(), m_left.clear(), m_palettes.clear(), m_ids.clear();
    m_thread.add([this] { m_writer.forget(); });
  }

  bool isBusy() const {
    return m_app.getCurrentTool()->isToolBusy() || m_app.areCellsDragged() ||
           m_document.isSaving();
  }

  void findLeft() {
    m_left.clear();
    for (TXshSimpleLevel *level : changedLevels(scene()))
      for (const TFrameId &fid : level->getFids())
        if (isChanged(level, fid) && !m_copied.count({level, fid}))
          m_left.push_back({level, fid});
    std::reverse(m_left.begin(), m_left.end());
  }

  int idOf(const TXshSimpleLevel *level) {
    return m_ids.insert({level, int(m_ids.size())}).first->second;
  }

  // False: there is none
  bool copyNext() {
    if (m_left.empty()) findLeft();
    if (m_left.empty()) return false;
    const Drawing d = m_left.back();
    m_left.pop_back();
    // what was found earlier may be gone
    TLevelSet *set         = scene()->getLevelSet();
    TXshSimpleLevel *level = nullptr;
    for (int i = 0; i < set->getLevelCount() && !level; ++i)
      if (set->getLevel(i) == static_cast<const TXshLevel *>(d.first))
        level = set->getLevel(i)->getSimpleLevel();
    if (!level || !level->isFid(d.second) || !isChanged(level, d.second))
      return true;
    m_copied.insert(d);
    TPaletteP &palette = m_palettes[level];
    if (!palette)
      palette =
          level->getPalette() ? level->getPalette()->clone() : new TPalette;
    const auto copy = std::make_shared<DrawingCopy>();
    if (copyDrawing(*copy,
                    level->getFullsampledFrame(d.second, ImageManager::none),
                    palette)) {
      const int id       = idOf(level);
      const TFrameId fid = d.second;
      m_thread.add([this, id, fid, copy] { m_writer.drawing(id, fid, *copy); });
    }
    return true;
  }

  void copyScene() {
    ToonzScene *scene    = this->scene();
    const TFilePath path = scene->decodeFilePath(scene->getScenePath());
    const auto copy      = std::make_shared<SceneCopy>(path);
    copy->name           = scene->getSceneName();
    if (!scene->isUntitled()) copy->path = path;
    if (const auto project = scene->getProject())
      copy->project = project->getProjectPath();

    // as ShellDocument::write() has them
    CleanupParameters *cp = scene->getProperties()->getCleanupParameters();
    const CleanupParameters before(*cp);
    cp->assign(&CleanupParameters::GlobalParameters, false);
    scene->write(copy->contents);
    cp->assign(&before, false);

    for (TXshSimpleLevel *level : changedLevels(scene)) {
      LevelEntry l;
      const LevelProperties *p = level->getProperties();
      l.id                     = idOf(level);
      l.name                   = level->getName();
      if (level->getPalette())
        l.palette = textOf(*level->getPalette(), "palette");
      l.hooks    = hooksOf(level);
      l.dpi      = p->getImageDpi();
      l.res      = p->getImageRes();
      l.bpp      = p->getBpp();
      l.hasAlpha = p->hasAlpha();
      l.file     = stampOf(scene->decodeFilePath(level->getPath()));
      std::map<TFrameId, TFrameId> onDisk;
      for (const auto &it : level->renumberTable())
        onDisk[it.second] = it.first;
      for (const TFrameId &fid : level->getFids()) {
        FrameEntry f;
        f.fid         = fid;
        const auto it = onDisk.find(fid);
        f.onDisk =
            it != onDisk.end() ? it->second : TFrameId(TFrameId::EMPTY_FRAME);
        f.isCopy = isChanged(level, fid);
        l.frames.push_back(f);
      }
      copy->levels.push_back(std::move(l));
    }
    m_thread.add([this, copy] { m_writer.scene(*copy); });
  }

  // The drawings of a scene that was read from a copy
  void restore(const fs::path &folder, const List &list, ToonzScene *scene) {
    for (const List::Level &l : list.levels) {
      TXshLevel *xl          = scene->getLevelSet()->getLevel(l.entry.name);
      TXshSimpleLevel *level = xl ? xl->getSimpleLevel() : nullptr;
      if (!level) continue;
      LevelProperties *p = level->getProperties();
      if (level->getFids().empty()) {
        // its file is not there: what that would have told
        p->setImageDpi(l.entry.dpi);
        p->setImageRes(l.entry.res);
        p->setBpp(l.entry.bpp);
        p->setHasAlpha(l.entry.hasAlpha);
      }
      if (!l.palette.empty()) {
        TIStream is(toPath(folder / l.palette));
        std::string tag;
        TPaletteP palette = new TPalette;
        if (is && is.matchTag(tag) && tag == "palette") {
          palette->loadData(is);
          TPalette *old = level->getPalette();
          if ((level->getType() & FULLCOLOR_TYPE) && old &&
              old == FullColorPalette::instance()->getPalette(scene)) {
            old->assign(palette.getPointer());
            old->setDirtyFlag(true);
          } else {
            if (old) palette->setRefImg(old->getRefImg());
            level->setPalette(palette.getPointer());
            palette->setDirtyFlag(true);
          }
        }
      }

      // pictures of the level's file that have another number now are read
      // before any changes. If the file was written since, it has the new ones
      const bool isFileTheSame =
          l.entry.file == stampOf(scene->decodeFilePath(level->getPath()));
      std::map<TFrameId, TImageP> images;
      std::set<TFrameId> wanted;
      for (const List::Frame &f : l.frames) {
        const TFrameId &fid = f.entry.fid, &onDisk = f.entry.onDisk;
        wanted.insert(fid);
        TImageP image;
        if (!f.file.empty()) {
          image = readDrawing(folder / f.file);
          if (!image)
            throw TSystemException(toPath(folder / f.file),
                                   "The file cannot be read.");
        } else if (isFileTheSame && !onDisk.isEmptyFrame() && onDisk != fid)
          if (TImageP there =
                  level->getFullsampledFrame(onDisk, ImageManager::none))
            image = there->cloneImage();
        if (image) images[fid] = image;
      }
      for (const TFrameId &fid : level->getFids())
        if (!wanted.count(fid)) level->eraseFrame(fid);
      for (const auto &it : images) level->setFrame(it.first, it.second);

      if (!l.hooks.empty()) {
        TIStream is(toPath(folder / l.hooks));
        std::string tag;
        if (is && is.matchTag(tag) && tag == "hooks") {
          level->getHookSet()->clearHooks();
          level->getHookSet()->loadData(is);
        }
      }
      level->setDirtyFlag(true);
    }
    scene->getXsheet()->updateFrameCount();
  }
};

//-----------------------------------------------------------------------------

ShellRecovery::ShellRecovery(ShellApplication &app, ShellDocument &document,
                             const TFilePath &folder)
    : m_imp(new Imp(app, document, folder)) {}

ShellRecovery::~ShellRecovery() {}

double ShellRecovery::preferredDelay() {
  // fifteen minutes is what the Qt application begins with
  const int minutes = Preferences::instance()->getAutosavePeriod();
  return 60 * (minutes > 0 && minutes != 15 ? minutes : 2);
}

void ShellRecovery::setDelay(double seconds) { m_imp->m_delay = seconds; }

//-----------------------------------------------------------------------------

double ShellRecovery::work() {
  Imp &d = *m_imp;
  d.m_thread.dropDone();
  std::wstring error = d.m_thread.takeError();
  double next        = 1;
  try {
    next = d.work();
  } catch (const TException &e) {
    error = e.getMessage();
  } catch (const std::exception &e) {
    error = ::to_wstring(e.what());
  }
  if (error.empty()) return next;
  // from the beginning, when the time has come again
  d.m_isCopying = false;
  d.changed();
  if (!d.m_isErrorTold) {
    d.m_isErrorTold = true;
    d.m_document.tell(withArgs(
        uiText("QObject",
               QT_TRANSLATE_NOOP("QObject",
                                 "The copy for recovering this scene could not "
                                 "be written: %1\nSave the scene to keep your "
                                 "changes.")),
        {error}));
  }
  return 1;
}

double ShellRecovery::Imp::work() {
  const double idle = 1;
  if (!scene()) return idle;
  if (!m_isCopying) {
    if (m_changedAt < 0) return idle;
    const double delay = m_delay >= 0 ? m_delay : preferredDelay();
    const double left  = m_changedAt + delay - now();
    if (left > 0) return std::min(left, idle);
    if (isBusy()) return 0.1;
    m_changedAt = -1;
    if (!m_document.isModified()) return idle;
    m_isCopying = true;
    m_copied.clear(), m_left.clear(), m_palettes.clear();
  }
  if (isBusy()) return 0.1;
  if (m_thread.waiting() >= MaxWaiting || copyNext()) return 0.02;
  copyScene();
  m_isCopying = false;
  m_changedAt = -1;  // all of it is in the copy
  m_copied.clear(), m_palettes.clear();
  return idle;
}

//-----------------------------------------------------------------------------

bool ShellRecovery::offer() {
  Imp &d = *m_imp;
  std::error_code e;
  std::vector<std::pair<List, std::unique_ptr<Folder>>> found;
  for (const auto &entry : fs::directory_iterator(d.m_base, e)) {
    // only what this wrote
    if (entry.is_symlink(e) || !entry.is_directory(e) ||
        !fs::is_regular_file(entry.path() / LockName, e))
      continue;
    std::unique_ptr<Folder> folder(new Folder);
    folder->path = entry.path();
    if (!folder->lock.take(folder->path)) continue;  // of one that still runs
    if (!fs::exists(folder->path / ListName, e)) {
      folder->remove();  // it ended before the first was complete
      continue;
    }
    try {
      List list = readList(folder->path);
      found.push_back({std::move(list), std::move(folder)});
    } catch (...) {
      // of a later version, or damaged: not ours to throw away
    }
  }
  std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) {
    return a.first.time > b.first.time;
  });
  for (auto &f : found) {
    List &list             = f.first;
    const fs::path &folder = f.second->path;
    switch (d.m_document.askToRecover(list.name, list.time)) {
    case ShellDocument::Host::Recovery::Discard:
      f.second->remove();
      break;
    case ShellDocument::Host::Recovery::Later:
      break;
    case ShellDocument::Host::Recovery::Recover:
      if (!d.m_document.openCopy(
              toPath(folder / list.contents), list.path, list.project,
              [&](ToonzScene *scene) { d.restore(folder, list, scene); }))
        break;
      // until there is a copy of what was opened, or it is saved
      const auto kept =
          std::make_shared<std::unique_ptr<Folder>>(std::move(f.second));
      d.m_thread.add([&d, kept] { d.m_writer.keep(std::move(*kept)); });
      d.changed();
      return true;
    }
  }
  return false;
}

//-----------------------------------------------------------------------------

void ShellRecovery::finish() { m_imp->m_thread.finish(); }
int ShellRecovery::writtenLists() const { return m_imp->m_writer.m_lists; }
int ShellRecovery::writtenDrawings() const {
  return m_imp->m_writer.m_drawings;
}
