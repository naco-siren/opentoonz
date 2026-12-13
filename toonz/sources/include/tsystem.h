#pragma once

#ifndef TSYSTEM_INCLUDED
#define TSYSTEM_INCLUDED

// #include "texception.h"

#ifndef _WIN32
#include <sys/stat.h>
#endif

#undef DVAPI
#undef DVVAR
#ifdef TSYSTEM_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================

#include "tfilepath.h"

// all info returned by stat and access
// plus 'toonz-like' info: what is it: directory, level, image, text, etc.

#include <string>
#include <vector>

// The functions and members that take or give these are for the code on the
// Qt side and are defined in tsystem_qt.cpp, which the build without Qt
// leaves out (doc/nexttoonz_core_noqt.md, section 6 and step 6a).
class QDateTime;
class QDir;
class QString;
class QStringList;

DVAPI std::ostream &operator<<(std::ostream &out,
                               const QDateTime &t);  // tsystem_qt.cpp

//! What stat and access say about a path, as QFileInfo said it. Until step
//! 6a of doc/nexttoonz_core_noqt.md it held a QFileInfo, and reported every
//! path as missing while there was no QCoreApplication; it now always
//! reports the file system as it is.
class DVAPI TFileStatus {
public:
  //! The permission bits, with QFileDevice::Permission's values.
  enum Permission {
    ReadOwner  = 0x4000,
    WriteOwner = 0x2000,
    ExeOwner   = 0x1000,
    ReadUser   = 0x0400,  //!< the current user may read (access(R_OK))
    WriteUser  = 0x0200,
    ExeUser    = 0x0100,
    ReadGroup  = 0x0040,
    WriteGroup = 0x0020,
    ExeGroup   = 0x0010,
    ReadOther  = 0x0004,
    WriteOther = 0x0002,
    ExeOther   = 0x0001
  };
  typedef int Permissions;

private:
  std::wstring m_path;
  bool m_exist       = false;
  bool m_isDirectory = false;
  bool m_isLink      = false;
  TINT64 m_size      = 0;
  Permissions m_permissions = 0;

public:
  TFileStatus(const TFilePath &path);
  QString getGroup() const;                  // tsystem_qt.cpp
  QString getUser() const;                   // tsystem_qt.cpp
  TINT64 getSize() const;
  QDateTime getLastModificationTime() const;  // tsystem_qt.cpp
  QDateTime getCreationTime() const;          // tsystem_qt.cpp
  //! The last modification, in milliseconds since the epoch, following a
  //! link (QFileInfo::lastModified().toMSecsSinceEpoch(); step 17e); 0 for
  //! a file that does not exist.
  TINT64 getLastModificationMsecs() const;
  bool isDirectory() const;
  bool isLink() const;
  Permissions getPermissions() const;

  bool doesExist() const { return m_exist; }
  bool isWritable() const { return (getPermissions() & WriteUser) != 0; }
  bool isReadable() const {
    return m_exist && (getPermissions() & ReadUser) != 0;
  }

  bool isWritableDir() const {
    return doesExist() && isDirectory() && isWritable();
  };
};

class DVAPI TSystemException final : public TException {
  TFilePath m_fname;
  int m_err;
  TString m_msg;

public:
  TSystemException() {}
  TSystemException(const TFilePath &, int);
  TSystemException(const TFilePath &, const std::string &);
  TSystemException(const TFilePath &, const std::wstring &);
  TSystemException(const std::string &);
  TSystemException(const std::wstring &msg);
  ~TSystemException() {}
  TString getMessage() const override;
};

// DVAPI ostream&operator<<(ostream&out, const TSystemException &e);

namespace TSystem {
// change names. No T (already in TSystem). Use the usual convention for
// compound names (capitals and no '_'). Let's use lowercase with initial
// capital e.g. MaxPathLen;

extern const int MaxPathLen;      // Maximum length of full path
extern const int MaxFNameLen;     // Maximum length of filename component
extern const int MaxHostNameLen;  // Maximum length of the host name  ==64

DVAPI bool doHaveMainLoop();
DVAPI void hasMainLoop(bool state);

// For command-line tools that still create a QApplication (tcomposer,
// tcleanup): call it before the QApplication is constructed. On macOS it
// makes AppKit ignore saved window state, so that a previous crash of any
// program in the app bundle cannot leave the tool waiting on the modal
// "reopen windows?" alert. Does nothing on other platforms.
DVAPI void disableWindowStateRestoration();

// DVAPI void enableFrameGrouping(bool on);
// DVAPI bool isFrameGroupingEnabled();

// add (at the end) to set
DVAPI void readDirectory(TFilePathSet &fpset, const QDir &dir,
                         bool groupFrames = true);  // tsystem_qt.cpp

DVAPI void readDirectory(TFilePathSet &fpset, const TFilePath &path,
                         bool groupFrames = true, bool onlyFiles = false,
                         bool getHiddenFiles = false);
DVAPI void readDirectory(TFilePathSet &fpset, const TFilePathSet &pathSet,
                         bool groupFrames = true, bool onlyFiles = false,
                         bool getHiddenFiles = false);
DVAPI void readDirectoryTree(TFilePathSet &fpset, const TFilePath &path,
                             bool groupFrames = true, bool onlyFiles = false);
DVAPI void readDirectoryTree(TFilePathSet &fpset, const TFilePathSet &pathSet,
                             bool groupFrames = true, bool onlyFiles = false);

// to retrieve the both lists with groupFrames option = on and off.
DVAPI void readDirectory(TFilePathSet &groupFpSet, TFilePathSet &allFpSet,
                         const TFilePath &path);

// return the folder path list which is readable and executable
DVAPI void readDirectory_Dir_ReadExe(TFilePathSet &dst, const TFilePath &path);

// return the folder item list which is readable and executable (only names)
DVAPI void readDirectory_DirItems(QStringList &dst,
                                  const TFilePath &path);  // tsystem_qt.cpp
DVAPI void readDirectory_DirItems(std::vector<std::wstring> &dst,
                                  const TFilePath &path);

// create a new set
DVAPI TFilePathSet readDirectory(const TFilePath &path, bool groupFrames = true,
                                 bool onlyFiles      = false,
                                 bool getHiddenFiles = false);
DVAPI TFilePathSet readDirectory(const TFilePathSet &pathSet,
                                 bool groupFrames    = true,
                                 bool onlyFiles      = false,
                                 bool getHiddenFiles = false);
DVAPI TFilePathSet readDirectoryTree(const TFilePath &path,
                                     bool groupFrames = true,
                                     bool onlyFiles   = false);
DVAPI TFilePathSet readDirectoryTree(const TFilePathSet &pathSet,
                                     bool groupFrames = true,
                                     bool onlyFiles   = false);

//
DVAPI TFilePathSet packLevelNames(const TFilePathSet &);

DVAPI TFilePath getHomeDirectory();
DVAPI TFilePath getTempDir();
DVAPI TFilePath getTestDir(std::string name = "verify_tnzcore");
DVAPI TFilePath getBinDir();
DVAPI TFilePath getDllDir();

/*!Returns the process id of the current process*/
DVAPI int getProcessId();

// note: these can throw exceptions!
// mkdir also creates the parent if it doesn't exist
DVAPI void mkDir(const TFilePath &path);
DVAPI void rmDir(const TFilePath &path);
DVAPI void rmDirTree(const TFilePath &path);
DVAPI void copyDir(const TFilePath &dst, const TFilePath &src);
DVAPI bool touchParentDir(const TFilePath &fp);

DVAPI void touchFile(const TFilePath &path);
DVAPI void copyFile(const TFilePath &dst, const TFilePath &src,
                    bool overwrite = true);
DVAPI void renameFile(const TFilePath &dst, const TFilePath &src,
                      bool overwrite = true);
// Atomically replace dst with src where supported. On failure the
// existing destination is left in place.
DVAPI void replaceFile(const TFilePath &dst, const TFilePath &src);
DVAPI void deleteFile(const TFilePath &dst);
DVAPI void hideFile(const TFilePath &dst);
DVAPI void moveFileToRecycleBin(const TFilePath &fp);
//! What moveFileToRecycleBin() calls, when set, instead of the system's own
//! trash (Windows, macOS; elsewhere, and on iOS, there is none and nothing
//! moves). The desktop sets one on Linux. Returns the one it replaces.
typedef void (*RecycleBinService)(const TFilePath &fp);
DVAPI RecycleBinService setRecycleBinService(RecycleBinService service);

DVAPI void copyFileOrLevel_throw(const TFilePath &dst, const TFilePath &src);
DVAPI bool renameImageSequence(const TFilePathSet &files,
                               const TFilePath &levelName, int prefixLength);
DVAPI void renameFileOrLevel_throw(const TFilePath &dst, const TFilePath &src,
                                   bool renamePalette = false);
DVAPI void removeFileOrLevel_throw(const TFilePath &fp);
DVAPI void hideFileOrLevel_throw(const TFilePath &fp);
DVAPI void moveFileOrLevelToRecycleBin_throw(const TFilePath &fp);

DVAPI bool doesExistFileOrLevel(const TFilePath &fp);
DVAPI bool copyFileOrLevel(const TFilePath &dst, const TFilePath &src);
DVAPI bool renameFileOrLevel(const TFilePath &dst, const TFilePath &src,
                             bool renamePalette = false);
DVAPI bool removeFileOrLevel(const TFilePath &fp);
DVAPI bool hideFileOrLevel(const TFilePath &fp);
DVAPI bool moveFileOrLevelToRecycleBin(const TFilePath &fp);

DVAPI void sleep(TINT64 delay);
inline void sleep(int ms) { sleep(static_cast<TINT64>(ms)); }

DVAPI TFilePathSet getDisks();

/*! returns disk size in Kbytes */
DVAPI TINT64 getDiskSize(const TFilePath &);

/* returns free disk size in Kbytes */
DVAPI TINT64 getFreeDiskSize(const TFilePath &);

/*! returns available physical (+ virtual mem if boolean=true)  memory in KBytes
 */
DVAPI TINT64 getFreeMemorySize(bool onlyPhysicalMemory);

/*! return total physical (+ virtual mem if boolean=true) memory in kbytes */
DVAPI TINT64 getMemorySize(bool onlyPhysicalMemory);

/*! return true if not enough memory. It can happen for 2 reasons:
      1) free physical memory is close to 0;
      2) the calling process has allocated the maximum amount of memory  allowed
   for a single process(typically, for a 32 bits machine, 2GB)*/

DVAPI bool memoryShortage();

/*! run an external viewer */
// DVAPI void showDocument(const TFilePath &dst);

DVAPI int getProcessorCount();

enum CPUExtensions {
  CPUExtensionsNone = 0x00000000L,
  // CpuSupportsCpuId      = 0x00000001L,
  // CpuSupportsFpu        = 0x00000002L,
  // CpuSupportsMmx        = 0x00000004L,
  // CpuSupportsIntegerSse = 0x00000008L,
  CpuSupportsSse  = 0x00000010L,
  CpuSupportsSse2 = 0x00000020L,
  // CpuSupports3DNow      = 0x00000040L,
  // CpuSupports3DNowExt   = 0x00000080L
};

/*! returns a bit mask containing the CPU extensions supported */
DVAPI long getCPUExtensions();

/*! enables/disables the CPU extensions, if available*/
// DVAPI void enableCPUExtensions(bool on);

// things to do:

// some study on memory mapped files

// investigate
DVAPI std::iostream openTemporaryFile();
// another idea is to have a TQualcosaP that returns a UniqueFileName
// and on the destructor deletes the file

// think about:
//  DVAPI void setFileProtection(const TFilePath &path, ???);

void DVAPI outputDebug(std::string s);

DVAPI bool isUNC(const TFilePath &fp);

//! Returns the filepath in UNC format
// ex.: TFilePath("O:\\temp").toUNC() == TFilePath("\\\\vega\\PERSONALI\\temp")
// if "\\\\vega\\PERSONALI\\" is mounted as "O:\\" on the local host
// A TException is thrown if the the conversion is not possible

DVAPI TFilePath toUNC(const TFilePath &fp);

/*!Returns the filepath in a format that refers to the local host
            ex.: TFilePath("\\\\dell530\\discoD\\temp").toLocalPath() ==
   TFilePath("C:\\temp")
      if the local host is "dell530"
     No conversion is done if the filepath already refers to the local host
     A TException is thrown if the the conversion is not possible
   */
DVAPI TFilePath toLocalPath(const TFilePath &fp);

//! Opens the document with the program the system associates with it,
//! through the current service (doc/nexttoonz_core_noqt.md, step 6c).
DVAPI bool showDocument(const TFilePath &fp);

//! The one place the showDocument service comes from: sets it and returns
//! the one it replaces; nullptr restores the core's own, which opens nothing
//! and returns false. The desktop's is QDesktopServices, or ShellExecute on
//! Windows (tnzqt).
typedef bool (*ShowDocumentService)(const TFilePath &fp);
DVAPI ShowDocumentService setShowDocumentService(ShowDocumentService service);

//! The places the system keeps a user's files of a kind (step 17e of
//! doc/nexttoonz_core_noqt.md), as QStandardPaths named them.
enum class StandardLocation { Documents, Desktop, Cache, AppLocalData, GenericData };

//! Every place of the kind, the first preferred
//! (QStandardPaths::standardLocations), through the current service.
DVAPI std::vector<std::wstring> standardLocations(StandardLocation which);

//! The place of the kind to write into, empty if there is none
//! (QStandardPaths::writableLocation), through the current service.
DVAPI std::wstring writableLocation(StandardLocation which);

//! The one place the service comes from: sets it and returns the one it
//! replaces; nullptr restores the core's own: the home folder's Documents
//! and Desktop and nothing else. The desktop's is QStandardPaths (tnzqt);
//! the iPad shell sets its own.
typedef std::vector<std::wstring> (*StandardLocationsService)(
    StandardLocation which, bool writable);
DVAPI StandardLocationsService
setStandardLocationsService(StandardLocationsService service);

//! The machine's host name and the user's name, as QHostInfo::localHostName
//! and the USER (USERNAME on Windows) of the environment gave them.
DVAPI std::wstring getHostNameW();
DVAPI std::wstring getUserNameW();
//! A path in the temporary folder that no file has: getTempDir(), a
//! backslash, field, and a random UUID as 32 hexadecimal digits.
DVAPI TFilePath getUniqueFileW(const std::wstring &field = L"");

// tsystem_qt.cpp: the QString versions of the above (step 6c), and two that
// stay on the Qt side: the Windows registry and the DLL black list.
DVAPI QDateTime getFileTime(const TFilePath &path);
DVAPI QString getHostName();
DVAPI QString getUserName();
DVAPI QString getSystemValue(const TFilePath &name);
//! getSystemValue(name).toStdString(), for code that does not use Qt types
DVAPI std::string getSystemValueUtf8(const TFilePath& name);

DVAPI bool isDLLBlackListed(QString dllFile);

}  // namespace TSystem

//
// Example of reading a directory:
// TFilePathSet dirContent = TSystem::readDirectory("C:\\temp");
// for(TFilePathSet::Iterator it = dirContent.begin(); it != dirContent.end();
// it++)
//    {
//     TFilePath fp = *it;
//     cout << fp << endl;
//    }
//

#endif
