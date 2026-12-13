// What TSystem asks of the desktop, with Qt (tsystem.cpp, tsystempd.cpp):
// opening a document, the standard locations and, on Linux, the trash. The
// build without Qt leaves this file out.

#include "tsystem.h"

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QUrl>
#ifdef LINUX
#include <QStorageInfo>
#include <QTextStream>
#endif

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#endif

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
  QUrl url = QUrl::fromLocalFile(QString::fromStdWString(path.getWideString()));
  if (!QDesktopServices::openUrl(url)) {
    qWarning("Can't open document: %s",
             QString::fromStdWString(path.getWideString()).toUtf8().constData());
    return false;
  }
  return true;
#endif
}

#ifdef LINUX
// The Linux branch of TSystem::moveFileToRecycleBin (tsystempd.cpp), moved
// here as it was (doc/nexttoonz_core_noqt.md, 8d-0).
void moveFileToRecycleBinWithQt(const TFilePath &fp) {
  using TSystem::outputDebug;
  //
  // From https://stackoverflow.com/questions/17964439/move-files-to-trash-recycle-bin-in-qt
  //
  QString fileToRecycle = QString::fromStdWString(fp.getWideString());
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
