// The members of TSystem and TFileStatus that take or give Qt types
// (tsystem.h), and the ones that still use Qt: everything on Windows, where
// tsystem.cpp's file-system code is not built, and elsewhere what step 6c of
// doc/nexttoonz_core_noqt.md gives the core its own versions of. The build
// without Qt leaves this file out.

#include "tsystem.h"
#include "tconvert.h"
#include "tsystem_qtsemantics.h"

#include <chrono>
#include <set>
#include <thread>

#include <QDateTime>
#include <QStringList>
#include <QProcess>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSettings>
#include <QVariant>
#include <QThread>
#include <QUrl>
#include <QCoreApplication>
#include <QUuid>
#include <QRegularExpression>
#include <QDesktopServices>
#include <QHostInfo>

#ifdef _WIN32
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <winnt.h>
#endif

#include <cwctype>  // Include the header for towlower

namespace {

inline QString toQString(const TFilePath &path) {
  return QString::fromStdWString(path.getWideString());
}

}  // namespace

//-----------------------------------------------------------------------------------
// TFileStatus: what only QFileInfo still gives

QString TFileStatus::getGroup() const {
  if (!m_exist) return QString();
  return QFileInfo(QString::fromStdWString(m_path)).group();
}

//-----------------------------------------------------------------------------------

QString TFileStatus::getUser() const {
  if (!m_exist) return QString();
  return QFileInfo(QString::fromStdWString(m_path)).owner();
}

//-----------------------------------------------------------------------------------

QDateTime TFileStatus::getLastAccessTime() const {
  if (!m_exist) return QDateTime();
  return QFileInfo(QString::fromStdWString(m_path)).lastRead();
}

//-----------------------------------------------------------------------------------

QDateTime TFileStatus::getLastModificationTime() const {
  if (!m_exist) return QDateTime();
  return QFileInfo(QString::fromStdWString(m_path)).lastModified();
}

//-----------------------------------------------------------------------------------

QDateTime TFileStatus::getCreationTime() const {
  if (!m_exist) return QDateTime();
  return QFileInfo(QString::fromStdWString(m_path)).birthTime();
}

//-----------------------------------------------------------------------------------

#ifdef _WIN32
TINT64 TFileStatus::getLastModificationMsecs() const {
  if (!m_exist) return 0;
  return QFileInfo(QString::fromStdWString(m_path))
      .lastModified()
      .toMSecsSinceEpoch();
}
#endif

#ifdef _WIN32

TFileStatus::TFileStatus(const TFilePath &path)
    : m_path(path.getWideString()) {
  QFileInfo fileInfo(QString::fromStdWString(m_path));
  m_exist = fileInfo.exists();
  if (m_exist) {
    m_isDirectory = fileInfo.isDir();
    m_size        = fileInfo.size();
    m_permissions = Permissions(int(fileInfo.permissions()));
  }
}

bool TFileStatus::isLink() const {
  return QFileInfo(QString::fromStdWString(m_path)).isSymLink();
}

#endif  // _WIN32

//------------------------------------------------------------

#ifdef _WIN32

//------------------------------------------------------------
// Windows: the process and its machine as Qt gives them (step 6c did the
// other systems in tsystem.cpp)

std::wstring TSystem::getHostNameW() {
  return QHostInfo::localHostName().toStdWString();
}

std::wstring TSystem::getUserNameW() {
  QStringList list = QProcess::systemEnvironment();
  for (int j = 0; j < list.size(); j++) {
    QString value = list.at(j);
    QString user;
    if (value.startsWith("USERNAME=")) user = value.right(value.size() - 9);
    if (!user.isEmpty()) return user.toStdWString();
  }
  return L"none";
}

TFilePath TSystem::getTempDir() {
  return TFilePath(QDir::tempPath().toStdString());
}

TFilePath TSystem::getBinDir() {
  TFilePath fp =
      TFilePath(QCoreApplication::applicationFilePath().toStdString());
  return fp.getParentDir();
}

TFilePath TSystem::getUniqueFileW(const std::wstring &wfield) {
  QString field = QString::fromStdWString(wfield);
  QString uuid  = QUuid::createUuid()
                     .toString(QUuid::Id128)
                     .replace("{", "")
                     .replace("}", "")
                     .replace("-", "");

  QString path = QDir::tempPath() + QString("\\") + field + uuid;

  return TFilePath(path.toStdString());
}

// As on the other platforms (tsystem.cpp). It went through
// dynamic_cast<LocalThread *>(QThread::currentThread()), null on every thread
// that is not a LocalThread, and called QThread::msleep on that: it worked
// only because msleep is static (known issue 35).
void TSystem::sleep(TINT64 delay) {
  std::this_thread::sleep_for(std::chrono::milliseconds(delay));
}

int TSystem::getProcessorCount() { return QThread::idealThreadCount(); }

//------------------------------------------------------------
// Windows: what tenv.cpp asks of tsystem_qtsemantics.h, from Qt itself

namespace TSystemQtSemantics {

std::wstring absolutePath(const std::wstring &path) {
  return QFileInfo(QString::fromStdWString(path)).absolutePath().toStdWString();
}

std::wstring canonicalFilePath(const std::wstring &path) {
  return QFileInfo(QString::fromStdWString(path))
      .canonicalFilePath()
      .toStdWString();
}

std::wstring currentPath() { return QDir::currentPath().toStdWString(); }

std::wstring applicationFilePath() {
  if (QCoreApplication::instance())
    return QCoreApplication::applicationFilePath().toStdWString();
  // without a QCoreApplication too (step 6c's decision)
  wchar_t buf[32768];
  DWORD n = GetModuleFileNameW(nullptr, buf, 32768);
  if (n == 0 || n >= 32768) return std::wstring();
  return QFileInfo(QString::fromWCharArray(buf, int(n)))
      .canonicalFilePath()
      .toStdWString();
}

std::wstring applicationDirPath() {
  std::wstring file = applicationFilePath();
  if (file.empty()) return file;
  return QFileInfo(QString::fromStdWString(file)).path().toStdWString();
}

std::string toLatin1(const std::wstring &s) {
  QByteArray ba = QString::fromStdWString(s).toLatin1();
  return std::string(ba.constData(), size_t(ba.size()));
}

std::wstring environmentVariable(const char *name) {
  return QString::fromLocal8Bit(qgetenv(name)).toStdWString();
}

}  // namespace TSystemQtSemantics

#endif  // _WIN32

//------------------------------------------------------------
// The QString versions

QString TSystem::getHostName() {
  return QString::fromStdWString(getHostNameW());
}

QString TSystem::getUserName() {
  return QString::fromStdWString(getUserNameW());
}

TFilePath TSystem::getUniqueFile(QString field) {
  return getUniqueFileW(field.toStdWString());
}

TFilePath TSystem::getUniqueFile() { return getUniqueFileW(L""); }

//------------------------------------------------------------

QString TSystem::getSystemValue(const TFilePath &name) {
  QStringList strlist = toQString(name).split("\\", Qt::SkipEmptyParts);

  if (strlist.size() <= 3 || strlist.at(0) != "SOFTWARE") {
    qWarning("Invalid system value path format");
    return QString();
  }

  QSettings qs(QSettings::SystemScope, strlist.at(1), strlist.at(2));

  QString varName;
  for (int i = 3; i < strlist.size(); i++) {
    varName += strlist.at(i);
    if (i < strlist.size() - 1) varName += "//";
  }

  return qs.value(varName).toString();
}

std::string TSystem::getSystemValueUtf8(const TFilePath &name) {
  return getSystemValue(name).toStdString();
}

//------------------------------------------------------------

// The built-in showDocument service of the build with Qt (tsystem.cpp)
bool showDocumentWithQt(const TFilePath &path) {
#ifdef _WIN32
  HINSTANCE ret = ShellExecuteW(0, L"open", path.getWideString().c_str(), 0, 0,
                                SW_SHOWNORMAL);

  // ShellExecute returns a value greater than 32 if successful
  if (reinterpret_cast<intptr_t>(ret) <= 32) {
    qWarning("Can't open document: %ls", path.getWideString().c_str());
    return false;
  }
  return true;
#else
  // Use QDesktopServices for cross-platform support
  QUrl url = QUrl::fromLocalFile(toQString(path));
  if (!QDesktopServices::openUrl(url)) {
    qWarning("Can't open document: %s", toQString(path).toUtf8().constData());
    return false;
  }
  return true;
#endif
}

//------------------------------------------------------------

bool TSystem::isDLLBlackListed(QString dllFile) {
  static const QStringList dllBlackList = {"lvcod64.dll", "ff_vfw.dll",
                                           "tsccvid64.dll", "hapcodec.dll"};

  for (const QString &blacklisted : dllBlackList) {
    if (dllFile.contains(blacklisted, Qt::CaseInsensitive)) {
      return true;
    }
  }

  return false;
}

//------------------------------------------------------------

namespace {
class CaselessFilepathLess final {
public:
  bool operator()(const TFilePath &a, const TFilePath &b) const {
    // Perform case sensitive compare, fallback to case insensitive.
    const std::wstring a_str = a.getWideString();
    const std::wstring b_str = b.getWideString();

    size_t i            = 0;
    int case_compare    = -1;
    const size_t maxLen = std::max(a_str.size(), b_str.size());
    for (size_t i = 0; i < maxLen; ++i) {
      wchar_t a_char = (i < a_str.size()) ? a_str[i] : L'\0';
      wchar_t b_char = (i < b_str.size()) ? b_str[i] : L'\0';

      if (a_char != b_char) {
        const wchar_t a_wchar = towlower(a_char);
        const wchar_t b_wchar = towlower(b_char);
        if (a_wchar < b_wchar) {
          return true;
        } else if (a_wchar > b_wchar) {
          return false;
        } else if (case_compare == -1) {
          case_compare = (a_char < b_char) ? 1 : 0;
        }
      }
    }
    return (case_compare == 1);
  }
};

}  // namespace

void TSystem::readDirectory(TFilePathSet &dst, const QDir &dir,
                            bool groupFrames) {
  if (!(dir.exists() && QFileInfo(dir.path()).isDir()))
    throw TSystemException(TFilePath(dir.path().toStdWString()),
                           " is not a directory");
  QStringList entries;
#ifdef _WIN32
  WIN32_FIND_DATA find_dir_data;
  QString dir_search_path = dir.absolutePath() + "\\*";
  QDir::Filters filter    = dir.filter();

  // store name filters
  bool hasNameFilter = false;
  QList<QRegularExpression> nameFilters;
  for (const QString &nameFilter : dir.nameFilters()) {
    if (nameFilter == "*") {
      hasNameFilter = false;
      break;
    }
    // Convert wildcard pattern to regular expression
    QString pattern =
        QRegularExpression::wildcardToRegularExpression(nameFilter);
    nameFilters.append(QRegularExpression(pattern));
    hasNameFilter = true;
  }

  auto addEntry = [&]() {
    // QDir::NoDotAndDotDot condition
    if (wcscmp(find_dir_data.cFileName, L".") != 0 &&
        wcscmp(find_dir_data.cFileName, L"..") != 0) {
      // QDir::Files condition
      if ((filter & QDir::Files) == 0 &&
          (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
        return;
      // QDir::Dirs condition
      if ((filter & QDir::Dirs) == 0 &&
          (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        return;
      // QDir::Hidden condition
      if ((filter & QDir::Hidden) == 0 &&
          (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN))
        return;

      QString fileName = QString::fromWCharArray(find_dir_data.cFileName);

      // name filter
      if (hasNameFilter) {
        bool matched = false;
        for (const QRegularExpression &regExp : nameFilters) {
          QRegularExpressionMatch match = regExp.match(fileName);
          if (match.hasMatch()) {
            matched = true;
            break;
          }
        }
        if (!matched) return;
      }

      entries.append(fileName);
    }
  };
  HANDLE hFind =
      FindFirstFile((const wchar_t *)dir_search_path.utf16(), &find_dir_data);
  if (hFind != INVALID_HANDLE_VALUE) {
    do {
      addEntry();
    } while (FindNextFile(hFind, &find_dir_data));
    FindClose(hFind);  // FIXED: Added FindClose
  }
#else
  entries = (dir.entryList(dir.filter() | QDir::NoDotAndDotDot));
#endif

  TFilePath dirPath(dir.path().toStdWString());

  std::set<TFilePath, CaselessFilepathLess> fpSet;

  for (const QString &entry : entries) {
    TFilePath path(dirPath + TFilePath(entry.toStdWString()));

    if (groupFrames && path.getDots() == "..") path = path.withFrame();

    fpSet.insert(path);
  }

  dst.insert(dst.end(), fpSet.begin(), fpSet.end());
}

//------------------------------------------------------------

#ifndef _WIN32

void TSystem::readDirectory_DirItems(QStringList &dst, const TFilePath &path) {
  std::vector<std::wstring> items;
  readDirectory_DirItems(items, path);
  for (const std::wstring &item : items) dst.append(QString::fromStdWString(item));
}

#else

//------------------------------------------------------------
// Windows: the file-system code as it was, on Qt

void TSystem::readDirectory_DirItems(std::vector<std::wstring> &dst,
                                     const TFilePath &path) {
  QStringList items;
  readDirectory_DirItems(items, path);
  for (const QString &item : items) dst.push_back(item.toStdWString());
}

//------------------------------------------------------------

void TSystem::readDirectory_DirItems(QStringList &dst, const TFilePath &path) {
  if (!TFileStatus(path).isDirectory())
    throw TSystemException(path, " is not a directory");

  QDir dir(toQString(path));

#ifdef _WIN32
  QString pathStr = toQString(path);
  if (pathStr.startsWith("\\\\") || pathStr.startsWith("//")) {
    dst = dir.entryList(QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Readable,
                        QDir::Name | QDir::LocaleAware);
    return;
  }

  // equivalent to sorting with QDir::LocaleAware
  auto const strCompare = [](const QString &s1, const QString &s2) {
    return QString::localeAwareCompare(s1, s2) < 0;
  };

  std::set<QString, decltype(strCompare)> entries(strCompare);

  WIN32_FIND_DATA find_dir_data;
  QString dir_search_path = dir.absolutePath() + "\\*";
  auto addEntry           = [&]() {
    // QDir::NoDotAndDotDot condition
    if (wcscmp(find_dir_data.cFileName, L".") != 0 &&
        wcscmp(find_dir_data.cFileName, L"..") != 0) {
      // QDir::AllDirs condition
      if (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY &&
          (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) == 0) {
        entries.insert(QString::fromWCharArray(find_dir_data.cFileName));
      }
    }
  };
  HANDLE hFind =
      FindFirstFile((const wchar_t *)dir_search_path.utf16(), &find_dir_data);
  if (hFind != INVALID_HANDLE_VALUE) {
    do {
      addEntry();
    } while (FindNextFile(hFind, &find_dir_data));
    FindClose(hFind);  // FIXED: Added FindClose
  }

  for (const QString &name : entries) dst.push_back(QString(name));

#else
  dst = dir.entryList(QDir::AllDirs | QDir::NoDotAndDotDot | QDir::Readable,
                      QDir::Name | QDir::LocaleAware);
#endif
}

//------------------------------------------------------------

void TSystem::readDirectory(TFilePathSet &groupFpSet, TFilePathSet &allFpSet,
                            const TFilePath &path) {
  if (!TFileStatus(path).isDirectory())
    throw TSystemException(path, " is not a directory");

  std::set<TFilePath, CaselessFilepathLess> fileSet_group;
  std::set<TFilePath, CaselessFilepathLess> fileSet_all;

  QStringList fil;
#ifdef _WIN32
  WIN32_FIND_DATA find_dir_data;
  QString dir_search_path = QDir(toQString(path)).absolutePath() + "\\*";
  auto addEntry           = [&]() {
    // QDir::NoDotAndDotDot condition
    if (wcscmp(find_dir_data.cFileName, L".") != 0 &&
        wcscmp(find_dir_data.cFileName, L"..") != 0) {
      // QDir::Files condition
      if ((find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 &&
          (find_dir_data.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) == 0) {
        fil.append(QString::fromWCharArray(find_dir_data.cFileName));
      }
    }
  };
  HANDLE hFind =
      FindFirstFile((const wchar_t *)dir_search_path.utf16(), &find_dir_data);
  if (hFind != INVALID_HANDLE_VALUE) {
    do {
      addEntry();
    } while (FindNextFile(hFind, &find_dir_data));
    FindClose(hFind);  // FIXED: Added FindClose
  }
#else
  fil = QDir(toQString(path))
            .entryList(QDir::Files | QDir::NoDotAndDotDot | QDir::Readable);
#endif

  if (fil.empty()) return;

  for (const QString &fi : fil) {
    TFilePath son = path + TFilePath(fi.toStdWString());

    // store all file paths
    fileSet_all.insert(son);

    // in case of the sequential files
    if (son.getDots() == "..") son = son.withFrame();

    // store the group. insertion avoids duplication of the item
    fileSet_group.insert(son);
  }

  groupFpSet.insert(groupFpSet.end(), fileSet_group.begin(),
                    fileSet_group.end());
  allFpSet.insert(allFpSet.end(), fileSet_all.begin(), fileSet_all.end());
}

//------------------------------------------------------------

void TSystem::readDirectory(TFilePathSet &dst, const TFilePath &path,
                            bool groupFrames, bool onlyFiles,
                            bool getHiddenFiles) {
  QDir dir(toQString(path));

  QDir::Filters filters(QDir::Files);
  if (!onlyFiles) filters |= QDir::Dirs;
  if (getHiddenFiles) filters |= QDir::Hidden;
  dir.setFilter(filters);

  readDirectory(dst, dir, groupFrames);
}

//------------------------------------------------------------

void TSystem::readDirectoryTree(TFilePathSet &dst, const TFilePath &path,
                                bool groupFrames, bool onlyFiles) {
  if (!TFileStatus(path).isDirectory())
    throw TSystemException(path, " is not a directory");

  std::set<TFilePath, CaselessFilepathLess> fpSet;

  QFileInfoList fil = QDir(toQString(path)).entryInfoList();
  for (const QFileInfo &fi : fil) {
    if (fi.fileName() == QString(".") || fi.fileName() == QString(".."))
      continue;
    TFilePath son = TFilePath(fi.filePath().toStdWString());
    if (TFileStatus(son).isDirectory()) {
      if (!onlyFiles) dst.push_back(son);
      readDirectoryTree(dst, son, groupFrames, onlyFiles);
    } else {
      if (groupFrames && son.getDots() == "..") {
        son = son.withFrame();
      }
      fpSet.insert(son);
    }
  }

  dst.insert(dst.end(), fpSet.begin(), fpSet.end());
}

//------------------------------------------------------------

TFilePathSet TSystem::getDisks() {
  TFilePathSet filePathSet;
  QFileInfoList fil = QDir::drives();
  for (const QFileInfo &fi : fil)
    filePathSet.push_back(TFilePath(fi.filePath().toStdWString()));

  return filePathSet;
}

//------------------------------------------------------------

namespace {
TFilePathSet getPathsToCreate(const TFilePath &path) {
  TFilePathSet pathList;
  if (path.isEmpty()) return pathList;
  TFilePath parentDir = path;
  while (!TFileStatus(parentDir).doesExist()) {
    if (parentDir == parentDir.getParentDir()) return TFilePathSet();
    pathList.push_back(parentDir);
    parentDir = parentDir.getParentDir();
  }
  return pathList;
}

void setPathsPermissions(const TFilePathSet &pathSet,
                         QFile::Permissions permissions) {
  for (const auto &path : pathSet) {
    QFile f(toQString(path));
    f.setPermissions(permissions);
  }
}
}  // namespace

// handle exception
void TSystem::mkDir(const TFilePath &path) {
  TFilePathSet pathSet = getPathsToCreate(path);
  QString qPath        = toQString(path);

  if (qPath.contains("+")) {
    throw TSystemException(path, "Invalid character '+' in path!");
  }

  if (!QDir::current().mkpath(qPath))
    throw TSystemException(path, "can't create folder!");

  setPathsPermissions(
      pathSet, QFile::ReadUser | QFile::WriteUser | QFile::ExeUser |
                   QFile::ReadGroup | QFile::WriteGroup | QFile::ExeGroup |
                   QFile::ReadOther | QFile::WriteOther | QFile::ExeOther);
}

//------------------------------------------------------------
// handle exception
void TSystem::rmDir(const TFilePath &path) {
  if (!QDir(toQString(path.getParentDir()))
           .rmdir(QString::fromStdString(path.getName())))
    throw TSystemException(path, "can't remove folder!");
}

// vinz

//------------------------------------------------------------

namespace {
void rmDirTree(const QString &path) {
  QFileInfoList fil = QDir(path).entryInfoList();
  for (const QFileInfo &fi : fil) {
    if (fi.fileName() == QString(".") || fi.fileName() == QString(".."))
      continue;
    QString son = fi.absoluteFilePath();
    if (QFileInfo(son).isDir())
      rmDirTree(son);
    else if (QFileInfo(son).isFile())
      if (!QFile::remove(son))
        throw TSystemException("can't remove file" + son.toStdString());
  }
  if (!QDir::current().rmdir(path))
    throw TSystemException("can't remove path!");
}

}  // namespace

//------------------------------------------------------------

void TSystem::rmDirTree(const TFilePath &path) { ::rmDirTree(toQString(path)); }

//------------------------------------------------------------

void TSystem::copyDir(const TFilePath &dst, const TFilePath &src) {
  QFileInfoList fil = QDir(toQString(src)).entryInfoList();

  QDir::current().mkdir(toQString(dst));

  for (const QFileInfo &fi : fil) {
    if (fi.fileName() == QString(".") || fi.fileName() == QString(".."))
      continue;
    if (fi.isDir()) {
      TFilePath srcDir = TFilePath(fi.filePath().toStdString());
      TFilePath dstDir = dst + srcDir.getName();
      copyDir(dstDir, srcDir);
    } else {
      TFilePath srcFi = dst + TFilePath(fi.fileName());
      QFile::copy(fi.filePath(), toQString(srcFi));
    }
  }
}

void TSystem::copyFile(const TFilePath &dst, const TFilePath &src,
                       bool overwrite) {
  if (dst.isEmpty()) {
    throw TSystemException(dst, "Destination path is empty!");
  }

  if (dst == src) return;

  // Create the containing folder before trying to copy or it will crash!
  touchParentDir(dst);

  const QString &qDst = toQString(dst);
  if (overwrite && QFile::exists(qDst)) {
    if (!QFile::remove(qDst))
      throw TSystemException(dst, "can't remove existing file!");
  }

  if (!QFile::copy(toQString(src), qDst))
    throw TSystemException(dst, "can't copy file!");
}

//------------------------------------------------------------

void TSystem::renameFile(const TFilePath &dst, const TFilePath &src,
                         bool overwrite) {
  if (dst.isEmpty()) {
    throw TSystemException(dst, "Destination path is empty!");
  }

  if (dst == src) return;

  const QString &qDst = toQString(dst);
  if (overwrite && QFile::exists(qDst)) {
    if (!QFile::remove(qDst))
      throw TSystemException(dst, "can't remove existing file!");
  }

  if (!QFile::rename(toQString(src), qDst))
    throw TSystemException(dst, "can't rename file!");
}

//------------------------------------------------------------

void TSystem::replaceFile(const TFilePath &dst,
                          const TFilePath &src) {
  if (dst.isEmpty())
    throw TSystemException(dst, "Destination path is empty!");

  if (dst == src) return;

#ifdef _WIN32
  const std::wstring srcPath = src.getWideString();
  const std::wstring dstPath = dst.getWideString();
  if (!MoveFileExW(srcPath.c_str(), dstPath.c_str(),
                   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
    throw TSystemException(dst, "can't replace file!");
#else
  const QByteArray srcPath = QFile::encodeName(toQString(src));
  const QByteArray dstPath = QFile::encodeName(toQString(dst));
  if (std::rename(srcPath.constData(), dstPath.constData()) != 0)
    throw TSystemException(dst, "can't replace file!");
#endif
}

//------------------------------------------------------------

// handle errors with GetLastError?
void TSystem::deleteFile(const TFilePath &fp) {
  if (!QFile::remove(toQString(fp)))
    throw TSystemException(fp, "can't delete file!");
}

//------------------------------------------------------------

void TSystem::hideFile(const TFilePath &fp) {
#ifdef _WIN32
  if (!SetFileAttributesW(fp.getWideString().c_str(), FILE_ATTRIBUTE_HIDDEN))
    throw TSystemException(fp, "can't hide file!");
#else  // MACOSX, and others
  TSystem::renameFile(TFilePath(fp.getParentDir() + L"." + fp.getLevelNameW()),
                      fp);
#endif
}

#endif  // _WIN32

//------------------------------------------------------------

#ifdef LINUX
#include <QStorageInfo>
#include <QTextStream>

// The Linux branch of TSystem::moveFileToRecycleBin (tsystempd.cpp), moved
// here as it was (doc/nexttoonz_core_noqt.md, 8d-0).
void moveFileToRecycleBinWithQt(const TFilePath &fp) {
  using TSystem::outputDebug;
  //
  // From https://stackoverflow.com/questions/17964439/move-files-to-trash-recycle-bin-in-qt
  //
  QString fileToRecycle = fp.getQString();
  QFileInfo FileName(fileToRecycle);

  QDateTime currentTime(QDateTime::currentDateTime());    // get system time

  // check if the file is on the local drive
  const QStorageInfo fileStorageInfo(fileToRecycle);
  const QStorageInfo homeStorageInfo(QDir::homePath());
  const bool isOnHomeDrive = fileStorageInfo == homeStorageInfo;

  QString trashFilePath = QDir::homePath() + "/.local/share/Trash/files/";    // this folder contains deleted files
  QString trashInfoPath = QDir::homePath() + "/.local/share/Trash/info/";     // this folder contains information about the deleted files

  // different paths are used for external drives
  if (!isOnHomeDrive) {
    //trashFilePath = fileStorageInfo.rootPath() + "/.Trash-1000/files/";
    //trashInfoPath = fileStorageInfo.rootPath() + "/.Trash-1000/info/";

    // TODO: Implement this... The standard is /.Trash-<UID>/...
    outputDebug("Deleting files on external drives in Linux is not implemented yet.");
    return;
  }

  // check paths exist
  if( !QDir(trashFilePath).exists() || !QDir(trashInfoPath).exists() ) {
    outputDebug("Could not find the right paths to send the file to the recycle bin.");
    return;
  }

  // create file for the "Trash/info" folder
  QFile infoFile(trashInfoPath + FileName.completeBaseName() + "." + FileName.completeSuffix() + ".trashinfo");     // filename+extension+.trashinfo

  infoFile.open(QIODevice::ReadWrite);

  QTextStream stream(&infoFile);

  stream << "[Trash Info]" << Qt::endl;
  stream << "Path=" + QString(QUrl::toPercentEncoding(FileName.absoluteFilePath(), "~_-./")) << Qt::endl;     // convert path to percentage encoded string
  stream << "DeletionDate=" + currentTime.toString("yyyy-MM-dd") + "T" + currentTime.toString("hh:mm:ss") << Qt::endl;      // get date and time in format YYYY-MM-DDThh:mm:ss

  infoFile.close();

  // move the original file to the "Trash/files" folder
  QDir file;
  file.rename(FileName.absoluteFilePath(), trashFilePath+FileName.completeBaseName() + "." + FileName.completeSuffix());  // rename(original path, trash path)
}
#endif

//------------------------------------------------------------

// The built-in standard locations of the build with Qt (tsystem.cpp)
std::vector<std::wstring> standardLocationsWithQt(TSystem::StandardLocation which,
                                                  bool writable) {
  QStandardPaths::StandardLocation q = QStandardPaths::DocumentsLocation;
  switch (which) {
  case TSystem::StandardLocation::Documents:
    q = QStandardPaths::DocumentsLocation;
    break;
  case TSystem::StandardLocation::Desktop:
    q = QStandardPaths::DesktopLocation;
    break;
  case TSystem::StandardLocation::Cache:
    q = QStandardPaths::CacheLocation;
    break;
  case TSystem::StandardLocation::AppLocalData:
    q = QStandardPaths::AppLocalDataLocation;
    break;
  case TSystem::StandardLocation::GenericData:
    q = QStandardPaths::GenericDataLocation;
    break;
  }
  std::vector<std::wstring> out;
  if (writable) {
    QString w = QStandardPaths::writableLocation(q);
    if (!w.isEmpty()) out.push_back(w.toStdWString());
  } else
    for (const QString &l : QStandardPaths::standardLocations(q))
      out.push_back(l.toStdWString());
  return out;
}
