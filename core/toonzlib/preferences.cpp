#include "toonz/preferences.h"

// TnzLib includes
#include "toonz/toonzfolders.h"
#include "toonz/tcamera.h"
#include "toonz/txshleveltypes.h"

// TnzBase includes
#include "tenv.h"
#include "tunit.h"

// TnzCore includes
#include "tsystem.h"
#include "tconvert.h"
#include "tkeyvaluestore.h"
#include "ttranslatabletext.h"
#include "tundo.h"
#include "tbigmemorymanager.h"
#include "timage_io.h"

#include <atomic>
#include <algorithm>
#include <cassert>
#include <climits>
#include <cwctype>
#include <iostream>
#include <limits>
#include <regex>

// The data of the preferences, without Qt (step 15c of
// doc/nexttoonz_core_noqt.md): the items, their file (preferences.ini, an
// injected TKeyValueStore: QSettings on the desktop, so that the file stays
// the same byte for byte), the level formats. The interface's view in Qt
// types is in preferences_qt.cpp.

//**********************************************************************************
//    Local namespace stuff
//**********************************************************************************

namespace {

typedef Preferences::LevelFormat LevelFormat;
typedef std::vector<LevelFormat> LevelFormatVector;
typedef TKeyValueStore::ValueType VT;

//-----------------------------------------------------------------

const char *s_levelFormats = "levelFormats";

const char *s_name = "name", *s_regexp = "regexp", *s_priority = "priority";

const char *s_dpiPolicy = "dpiPolicy", *s_dpi = "dpi",
           *s_subsampling = "subsampling", *s_antialias = "antialias",
           *s_premultiply = "premultiply", *s_whiteTransp = "whiteTransp",
           *s_colorSpaceGamma = "colorSpaceGamma";

//=================================================================

// A whole decimal number, as QString::toInt reads it (surrounding white
// space ignored, a sign, ASCII digits only); 0 otherwise.
int toIntAsQString(const std::wstring &s) {
  size_t b = 0, e = s.size();
  while (b < e && std::iswspace(s[b])) ++b;
  while (e > b && std::iswspace(s[e - 1])) --e;
  if (b == e) return 0;
  bool negative = false;
  if (s[b] == L'+' || s[b] == L'-') negative = s[b++] == L'-';
  if (b == e) return 0;
  long long n = 0;
  for (size_t i = b; i < e; ++i) {
    if (s[i] < L'0' || s[i] > L'9') return 0;
    n = n * 10 + (s[i] - L'0');
    if (n > (long long)INT_MAX + 1) return 0;
  }
  if (negative) n = -n;
  if (n < INT_MIN || n > INT_MAX) return 0;
  return (int)n;
}

// "r g b a" as Preferences writes a colour. Fewer than four parts cannot be
// read (known issue 88); a part out of 0-255 makes the colour invalid,
// which reads as 0 0 0 0 (QColor(r, g, b, a) of Qt 5.14 on).
bool stringToColor(const std::wstring &str, TPixel32 &color) {
  std::vector<std::wstring> parts(1);
  for (wchar_t c : str)
    if (c == L' ')
      parts.emplace_back();
    else
      parts.back() += c;
  if (parts.size() < 4) return false;
  int v[4];
  for (int i = 0; i < 4; ++i) v[i] = toIntAsQString(parts[i]);
  for (int i = 0; i < 4; ++i)
    if (v[i] < 0 || v[i] > 255) {
      color = TPixel32(0, 0, 0, 0);
      return true;
    }
  color = TPixel32(v[0], v[1], v[2], v[3]);
  return true;
}

std::wstring colorToString(const TPixel32 &color) {
  return std::to_wstring(color.r) + L" " + std::to_wstring(color.g) + L" " +
         std::to_wstring(color.b) + L" " + std::to_wstring(color.m);
}

// QColor::setRed and the like clamp
int clampedComponent(int v) { return std::max(0, std::min(v, 255)); }

static void setCurrentUnits(std::string measureName, std::string units) {
  TMeasure *m = TMeasureManager::instance()->get(measureName);
  if (!m) return;
  TUnit *u = m->getUnit(::to_wstring(units));
  if (!u) return;
  m->setCurrentUnit(u);
}

//-----------------------------------------------------------------

// QString's order: UTF-16 code units
std::u16string utf16(const std::wstring &s) {
  std::u16string out;
  for (wchar_t c : s) {
    unsigned long u = (unsigned long)c;
    if (sizeof(wchar_t) > 2 && u > 0xFFFF) {
      u -= 0x10000;
      out += char16_t(0xD800 + (u >> 10));
      out += char16_t(0xDC00 + (u & 0x3FF));
    } else
      out += char16_t(u);
  }
  return out;
}

inline bool formatLess(const Preferences::LevelFormat &a,
                       const Preferences::LevelFormat &b) {
  return (a.m_priority > b.m_priority  // Note: '>' used here - we want inverse
          ||
          (!(b.m_priority >
             a.m_priority)  // sorting on priority, higher priorities come first
           && utf16(a.m_name) < utf16(b.m_name)));
}

// The built-in formats' names, translated as the interface's language
// (Preferences::tr before step 15c: the same context and texts, the same
// entries of toonzlib.ts). They are stored in the file translated.
std::wstring formatName(const char *source) {
  return translateForData(TTranslatableText("Preferences", source));
}

//=================================================================

void getDefaultLevelFormats(LevelFormatVector &lfv) {
  lfv.resize(2);

  // Initialize first format with local reference
  {
    LevelFormat &lf = lfv[0];
    lf.m_name = formatName(QT_TRANSLATE_NOOP("Preferences", "Retas Level Format"));
    lf.m_pathFormat            = L".+[0-9]{4,4}\\.tga";
    lf.m_options.m_whiteTransp = true;
    lf.m_options.m_antialias   = 70;
  }

  // For all PSD files, set the premultiply options to layers
  {
    LevelFormat &lf = lfv[1];
    lf.m_name       = formatName(QT_TRANSLATE_NOOP("Preferences", "Adobe Photoshop"));
    lf.m_pathFormat = L"..*\\.psd";
    lf.m_options.m_premultiply = true;
  }

  // For all PNG files, set premultiply by default
  // UPDATE: From V1.5, PNG images are premultiplied on loading
  // lfv[2].m_name                  = Preferences::tr("PNG");
  // lfv[2].m_pathFormat            = QRegularExpression("..*\\.png",
  // QRegularExpression::CaseInsensitiveOption);
  // lfv[2].m_options.m_premultiply = true;
}

//=================================================================

// An array element of QSettings: "levelFormats/1/name"...
std::string arrayKey(int index, const char *field) {
  return std::string(s_levelFormats) + "/" + std::to_string(index + 1) + "/" +
         field;
}

void setValue(TKeyValueStore &settings, int index, const LevelOptions &lo) {
  settings.setIntValue(arrayKey(index, s_dpiPolicy), int(lo.m_dpiPolicy));
  settings.setDoubleValue(arrayKey(index, s_dpi), lo.m_dpi);
  settings.setIntValue(arrayKey(index, s_subsampling), lo.m_subsampling);
  settings.setIntValue(arrayKey(index, s_antialias), lo.m_antialias);
  settings.setIntValue(arrayKey(index, s_premultiply), int(lo.m_premultiply));
  settings.setIntValue(arrayKey(index, s_whiteTransp), int(lo.m_whiteTransp));
  settings.setDoubleValue(arrayKey(index, s_colorSpaceGamma),
                          lo.m_colorSpaceGamma);
}

//-----------------------------------------------------------------

void getValue(const TKeyValueStore &settings, int index, LevelOptions &lo) {
  int dpiPolicy =
      settings.intValue(arrayKey(index, s_dpiPolicy), int(lo.m_dpiPolicy));
  lo.m_dpiPolicy = LevelOptions::DpiPolicy(dpiPolicy);
  lo.m_dpi       = settings.doubleValue(arrayKey(index, s_dpi), lo.m_dpi);
  lo.m_subsampling =
      settings.intValue(arrayKey(index, s_subsampling), lo.m_subsampling);
  lo.m_antialias =
      settings.intValue(arrayKey(index, s_antialias), lo.m_antialias);
  lo.m_premultiply = (settings.intValue(arrayKey(index, s_premultiply),
                                        lo.m_premultiply) != 0);
  lo.m_whiteTransp = (settings.intValue(arrayKey(index, s_whiteTransp),
                                        lo.m_whiteTransp) != 0);
  lo.m_colorSpaceGamma = settings.doubleValue(
      arrayKey(index, s_colorSpaceGamma), lo.m_colorSpaceGamma);
}

//-----------------------------------------------------------------

void setValue(TKeyValueStore &settings, int index, const LevelFormat &lf) {
  settings.setStringValue(arrayKey(index, s_name), lf.m_name);
  settings.setStringValue(arrayKey(index, s_regexp), lf.m_pathFormat);
  settings.setIntValue(arrayKey(index, s_priority), lf.m_priority);
  setValue(settings, index, lf.m_options);
}

//-----------------------------------------------------------------

void getValue(const TKeyValueStore &settings, int index, LevelFormat &lf) {
  lf.m_name = settings.stringValue(arrayKey(index, s_name), lf.m_name);
  lf.m_pathFormat =
      settings.stringValue(arrayKey(index, s_regexp), lf.m_pathFormat);
  lf.m_priority =
      settings.intValue(arrayKey(index, s_priority), lf.m_priority);
  getValue(settings, index, lf.m_options);
}

//-----------------------------------------------------------------

// As QSettings::beginWriteArray with the size, one group per element.
void _setValue(TKeyValueStore &settings, const LevelFormatVector &lfv) {
  int lf, lfCount = int(lfv.size());

  settings.remove(s_levelFormats);

  settings.setIntValue(std::string(s_levelFormats) + "/size", lfCount);
  for (lf = 0; lf != lfCount; ++lf) setValue(settings, lf, lfv[lf]);
}

//-----------------------------------------------------------------

void getValue(TKeyValueStore &settings, LevelFormatVector &lfv) {
  if (!settings.containsGroup(s_levelFormats))
    return;  // Default is no level formats - use builtins

  // as QSettings::beginReadArray: lfCount could be 0
  int lfCount = settings.intValue(std::string(s_levelFormats) + "/size", 0);
  lfv.resize(lfCount);

  for (int lf = 0; lf != lfCount; ++lf) getValue(settings, lf, lfv[lf]);

  // From OT V1.5, PNG images are premultiplied on loading.
  // Leaving the premultiply option will cause unwanted double operation.
  // So, check the loaded options and modify it "silently".
  bool changed                   = false;
  LevelFormatVector::iterator it = lfv.begin();
  while (it != lfv.end()) {
    if ((*it).m_name == formatName(QT_TRANSLATE_NOOP("Preferences", "PNG")) &&
        (*it).m_pathFormat == L"..*\\.png" &&
        (*it).m_options.m_premultiply == true) {
      LevelOptions defaultValue;
      defaultValue.m_premultiply = true;
      // If other parameters are the same as default, just erase the item
      if ((*it).m_options == defaultValue) it = lfv.erase(it);
      // If there are some adjustments by user, then disable only premultiply
      // option
      else {
        (*it).m_options.m_premultiply = false;
        ++it;
      }
      changed = true;
    }
    // Remove the "empty" condition which may have been inserted due to a
    // previous bug
    else if ((*it).m_name.empty() && (*it).m_pathFormat == L".*" &&
             (*it).m_priority == 1 && (*it).m_options == LevelOptions()) {
      it      = lfv.erase(it);
      changed = true;
    } else
      ++it;
  }
  // Overwrite the setting
  if (changed) _setValue(settings, lfv);
}

//-----------------------------------------------------------------

// A value given for an item, made a value of the item's type.
PreferencesValue coerced(PreferencesItemType type,
                         const PreferencesValue &value) {
  switch (type) {
  case PreferencesItemType::Double:
    if (auto i = std::get_if<int>(&value)) return double(*i);
    break;
  case PreferencesItemType::Int:
    if (auto d = std::get_if<double>(&value)) return int(*d);
    break;
  default:
    break;
  }
  return value;
}

}  // namespace

namespace {
std::atomic<Preferences::LevelFormatMatcher> levelFormatMatcher{nullptr};
}  // namespace

//**********************************************************************************
//    Preferences::LevelFormat implementation
//**********************************************************************************

bool Preferences::LevelFormat::matches(const TFilePath &fp) const {
  LevelFormatMatcher matcher = levelFormatMatcher.load();
  return (matcher ? matcher : &matchesWithStdRegex)(m_pathFormat,
                                                    fp.getWideString());
}

Preferences::LevelFormatMatcher Preferences::setLevelFormatMatcher(
    LevelFormatMatcher matcher) {
  return levelFormatMatcher.exchange(matcher);
}

bool Preferences::matchesWithStdRegex(const std::wstring &pattern,
                                      const std::wstring &path) {
  try {
    const std::wregex re(pattern, std::regex_constants::ECMAScript |
                                      std::regex_constants::icase);
    std::wsmatch m;
    return std::regex_search(path, m, re,
                             std::regex_constants::match_continuous) &&
           m.length(0) == (std::ptrdiff_t)path.size();
  } catch (const std::regex_error &) {
    return false;  // a pattern std::regex cannot compile matches nothing
  }
}

//**********************************************************************************
//    Preferences implementation
//**********************************************************************************

Preferences::Preferences() {
  // Load preference file
  TFilePath layoutDir = ToonzFolder::getMyModuleDir();
  TFilePath prefPath  = layoutDir + TFilePath("preferences.ini");

  if (!prefPath.isAbsolute()) {
    // No stuff folder (tconverter with no SystemVar.ini, not portable): the
    // preferences are the defaults, read from nowhere and written nowhere,
    // rather than a profiles folder made in the current one (known issue 30)
    m_settings = TKeyValueStore::empty();
  } else {
    // In case the personal settings do not exist (for new users)
    if (!TFileStatus(prefPath).doesExist()) {
      TFilePath templatePath =
          ToonzFolder::getTemplateModuleDir() + TFilePath("preferences.ini");
      // If there is a template, copy it to the personal one
      if (TFileStatus(templatePath).doesExist())
        TSystem::copyFile(prefPath, templatePath);
    }

    m_settings = TKeyValueStore::open(prefPath);
  }

  initializeOptions();

  definePreferenceItems();
  // Resolve compatibility for deprecated items
  resolveCompatibility();

  // Initialize environment based on loaded preferences
  setUnits();
  setCameraUnits();
  setUndoMemorySize();

  // Load level formats
  getDefaultLevelFormats(m_levelFormats);
  getValue(*m_settings, m_levelFormats);
  std::sort(m_levelFormats.begin(),
            m_levelFormats.end(),  // Format sorting must be
            formatLess);           // enforced

  {
    const std::wstring room = getStringValueW(CurrentRoomChoice);
    bool found              = false;
    for (const auto &entry : m_roomMaps)
      if (entry.second == room) found = true;
    // (no rooms without a stuff folder, known issue 30)
    if (!found && !m_roomMaps.empty())
      setValue(CurrentRoomChoice, m_roomMaps.begin()->second);
  }

  if (std::find(m_styleSheetList.begin(), m_styleSheetList.end(),
                getStringValueW(CurrentStyleSheetName)) ==
      m_styleSheetList.end())
    setValue(CurrentStyleSheetName, std::wstring(L"Default"));

  if (std::find(m_languageList.begin(), m_languageList.end(),
                getStringValueW(CurrentLanguageName)) == m_languageList.end())
    setValue(CurrentLanguageName, std::wstring(L"English"));

  TImageWriter::setBackgroundColor(getColorValue(rasterBackgroundColor));
}

//-----------------------------------------------------------------

Preferences::~Preferences() {
  // DO NOT REMOVE
}

//-----------------------------------------------------------------

void Preferences::save() { m_settings->sync(); }

//-----------------------------------------------------------------

Preferences *Preferences::instance() {
  static Preferences _instance;
  return &_instance;
}

//-----------------------------------------------------------------
// Load and initialize options for languages, styles and rooms

void Preferences::initializeOptions() {
  // Load languages
  TFilePath lang_path = TEnv::getConfigDir() + "loc";
  TFilePathSet lang_fpset;
  m_languageList.push_back(L"English");

  try {
    TFileStatus langPathFs(lang_path);

    if (langPathFs.doesExist() && langPathFs.isDirectory()) {
      TSystem::readDirectory(lang_fpset, lang_path, true, false);
    }

    for (auto const &newPath : lang_fpset) {
      if (newPath == lang_path) continue;
      if (TFileStatus(newPath).isDirectory())
        m_languageList.push_back(newPath.getWideName());
    }
  } catch (...) {
  }

  // Load styles
  TFilePath path(TEnv::getConfigDir() + "qss");
  TFilePathSet fpset;
  try {
    TSystem::readDirectory(fpset, path, true, false);
    for (auto const &newPath : fpset) {
      if (newPath == path) continue;
      m_styleSheetList.push_back(newPath.getWideName());
    }
  } catch (...) {
  }

  // Load rooms or layouts
  TFilePath room_path(ToonzFolder::getRoomsDir());
  TFilePathSet room_fpset;
  try {
    TSystem::readDirectory(room_fpset, room_path, true, false);
    int i = 0;
    for (auto const &newPath : room_fpset) {
      if (newPath == room_path) continue;
      if (TFileStatus(newPath).isDirectory()) {
        m_roomMaps[i] = newPath.getWideName();
        i++;
      }
    }
  } catch (...) {
  }
}

//-----------------------------------------------------------------

void Preferences::definePreferenceItems() {
  // General
  define(defaultViewerEnabled, "defaultViewerEnabled", PreferencesItemType::Bool, false);
  define(rasterOptimizedMemory, "rasterOptimizedMemory", PreferencesItemType::Bool,
         false);
  define(startupPopupEnabled, "startupPopupEnabled", PreferencesItemType::Bool, true);
  define(undoMemorySize, "undoMemorySize", PreferencesItemType::Int, 100, 0, 2000);
  define(taskchunksize, "taskchunksize", PreferencesItemType::Int, 10, 1, 2000);
  define(sceneNumberingEnabled, "sceneNumberingEnabled", PreferencesItemType::Bool,
         false);
  define(watchFileSystemEnabled, "watchFileSystemEnabled", PreferencesItemType::Bool,
         true);
  define(fileBrowserFolderDoubleClick, "fileBrowserFolderDoubleClick",
         PreferencesItemType::Bool, false);
  define(projectRoot, "projectRoot", PreferencesItemType::Int, 0x08);
  define(customProjectRoot, "customProjectRoot", PreferencesItemType::String, std::wstring(L""));
  define(pathAliasPriority, "pathAliasPriority", PreferencesItemType::Int,
         static_cast<int>(ProjectFolderOnly));

  setCallBack(undoMemorySize, &Preferences::setUndoMemorySize);
  define(lazyLoadRooms, "lazyLoadRooms", PreferencesItemType::Bool, true);

  // Interface
  define(CurrentStyleSheetName, "CurrentStyleSheetName", PreferencesItemType::String,
         std::wstring(L"Default"));

  // Qt has a bug in recent versions that Menu item does not show correctly
  // (QTBUG-90242). The current OT handles this issue by applying an extra
  // adjustment for Qt versions 5.9.x. Update: Issue confirmed fixed in
  // Qt 5.12.8 and above, no longer affecting Qt 5.15 and later.
  std::wstring defaultAditionalSheet;

  define(additionalStyleSheet, "additionalStyleSheet", PreferencesItemType::String,
         defaultAditionalSheet);
  define(iconTheme, "iconTheme", PreferencesItemType::Bool, false);
  define(pixelsOnly, "pixelsOnly", PreferencesItemType::Bool, false);
  define(oldUnits, "oldUnits", PreferencesItemType::String, std::wstring(L"mm"));
  define(oldCameraUnits, "oldCameraUnits", PreferencesItemType::String, std::wstring(L"inch"));
  define(linearUnits, "linearUnits", PreferencesItemType::String, std::wstring(L"mm"));
  define(cameraUnits, "cameraUnits", PreferencesItemType::String, std::wstring(L"inch"));
  define(CurrentRoomChoice, "CurrentRoomChoice", PreferencesItemType::String, std::wstring(L"Default"));
  define(functionEditorToggle, "functionEditorToggle", PreferencesItemType::Int,
         static_cast<int>(ShowGraphEditorInPopup));
  define(moveCurrentFrameByClickCellArea, "moveCurrentFrameByClickCellArea",
         PreferencesItemType::Bool, true);
  define(actualPixelViewOnSceneEditingMode, "actualPixelViewOnSceneEditingMode",
         PreferencesItemType::Bool, false);
  define(syncSceneAndLevelView, "syncSceneAndLevelView",
         PreferencesItemType::Bool, true);
  define(showRasterImagesDarkenBlendedInViewer,
         "showRasterImagesDarkenBlendedInViewer", PreferencesItemType::Bool, false);
  define(iconSize, "iconSize", PreferencesItemType::Size, TDimension(80, 45), TDimension(10, 10),
         TDimension(400, 400));
  define(viewShrink, "viewShrink", PreferencesItemType::Int, 1, 1, 20);
  define(viewStep, "viewStep", PreferencesItemType::Int, 1, 1, 20);
  define(viewerZoomCenter, "viewerZoomCenter", PreferencesItemType::Int,
         0);  // Mouse Cursor
  define(CurrentLanguageName, "CurrentLanguageName", PreferencesItemType::String,
         std::wstring(L"English"));
#ifdef _WIN32
  std::wstring defaultFont(L"Segoe UI");
#elif defined(MACOSX)
  std::wstring defaultFont(L"Helvetica Neue");
#else
  std::wstring defaultFont(L"Helvetica");
#endif
  define(interfaceFont, "interfaceFont", PreferencesItemType::String, defaultFont);
  define(interfaceFontStyle, "interfaceFontStyle", PreferencesItemType::String,
         std::wstring(L"Regular"));
  define(colorCalibrationEnabled, "colorCalibrationEnabled", PreferencesItemType::Bool,
         false);
  define(colorCalibrationLutPaths, "colorCalibrationLutPaths",
         PreferencesItemType::StringMap, PreferencesStringMap());
  define(displayIn30bit, "displayIn30bit", PreferencesItemType::Bool, false);

  // Hide menu icons by default in macOS since the icon color may not match with
  // the system color theme
#ifdef MACOSX
  bool defIconsVisible = false;
#else
  bool defIconsVisible = true;
#endif
  define(showIconsInMenu, "showIconsInMenu", PreferencesItemType::Bool, defIconsVisible);
  define(showRoomBindButtons, "showRoomBindButtons", PreferencesItemType::Bool, true);
  define(customHelpLink, "customHelpLink", PreferencesItemType::String, std::wstring(L""));

  setCallBack(pixelsOnly, &Preferences::setPixelsOnly);
  setCallBack(linearUnits, &Preferences::setUnits);
  setCallBack(cameraUnits, &Preferences::setCameraUnits);

  define(viewerIndicatorEnabled, "viewerIndicatorEnabled", PreferencesItemType::Bool,
         true);
  define(restoreViewerViewFromLastSession, "restoreViewerViewFromLastSession",
         PreferencesItemType::Bool, false);
  define(togglePanelWithShortcut, "togglePanelWithShortcut", PreferencesItemType::Bool,
         false);
  define(RestoreStyleEditorTab, "RestoreStyleEditorTab", PreferencesItemType::Bool, true);

  // Visualization
  define(show0ThickLines, "show0ThickLines", PreferencesItemType::Bool, true);
  define(regionAntialias, "regionAntialias", PreferencesItemType::Bool, false);
  define(rasterizeAntialias, "rasterizeAntialias", PreferencesItemType::Bool, false);

  // Loading
  define(importPolicy, "importPolicy", PreferencesItemType::Int, 0);    // Always ask
  define(renamePolicy, "renamePolicy", PreferencesItemType::Int, 0);    // Always ask
  define(convertPolicy, "convertPolicy", PreferencesItemType::Int, 0);  // Always ask
  define(autoExposeEnabled, "autoExposeEnabled", PreferencesItemType::Bool, true);
  define(subsceneFolderEnabled, "subsceneFolderEnabled", PreferencesItemType::Bool, true);
  define(removeSceneNumberFromLoadedLevelName,
         "removeSceneNumberFromLoadedLevelName", PreferencesItemType::Bool, false);
  define(IgnoreImageDpi, "IgnoreImageDpi", PreferencesItemType::Bool, false);
  define(rasterLevelCachingBehavior, "rasterLevelCachingBehavior",
         PreferencesItemType::Int, 0);  // On Demand
  define(columnIconLoadingPolicy, "columnIconLoadingPolicy", PreferencesItemType::Int,
         static_cast<int>(LoadAtOnce));
  define(autoRemoveUnusedLevels, "autoRemoveUnusedLevels", PreferencesItemType::Bool,
         false);

  // "levelFormats" need to be handled separately

  // Saving
  define(autosaveEnabled, "autosaveEnabled", PreferencesItemType::Bool, false);
  define(autosavePeriod, "autosavePeriod", PreferencesItemType::Int, 15, 1, 60);
  define(autosaveSceneEnabled, "autosaveSceneEnabled", PreferencesItemType::Bool, true);
  define(autosaveOtherFilesEnabled, "autosaveOtherFilesEnabled",
         PreferencesItemType::Bool, true);
  define(replaceAfterSaveLevelAs, "replaceAfterSaveLevelAs", PreferencesItemType::Bool,
         true);
  define(backupEnabled, "backupEnabled", PreferencesItemType::Bool, true);
  define(backupKeepCount, "backupKeepCount", PreferencesItemType::Int, 1, 1,
         std::numeric_limits<int>::max());
  define(rasterBackgroundColor, "rasterBackgroundColor", PreferencesItemType::Color,
         TPixel32::White);
  define(resetUndoOnSavingLevel, "resetUndoOnSavingLevel", PreferencesItemType::Bool,
         true);

  setCallBack(rasterBackgroundColor, &Preferences::setRasterBackgroundColor);
  setCallBack(autosaveEnabled, &Preferences::enableAutosave);
  setCallBack(autosavePeriod, &Preferences::setAutosavePeriod);

  // Import / Export
  define(ffmpegPath, "ffmpegPath", PreferencesItemType::String, std::wstring(L""));
  define(ffmpegTimeout, "ffmpegTimeout", PreferencesItemType::Int, 600, 1,
         std::numeric_limits<int>::max());
  define(fastRenderPath, "fastRenderPath", PreferencesItemType::String, std::wstring(L"desktop"));
  define(ffmpegMultiThread, "ffmpegMultiThread", PreferencesItemType::Bool, false);
  // Unused since step 13b of doc/nexttoonz_core_noqt.md (QuickTime gone):
  // still read, and kept in the file as it was (decision Q13-C).
  define(quickTimeBackend, "quickTimeBackend", PreferencesItemType::Bool, false);
  define(rhubarbPath, "rhubarbPath", PreferencesItemType::String, std::wstring(L""));
  define(rhubarbTimeout, "rhubarbTimeout", PreferencesItemType::Int, 600, 0,
         std::numeric_limits<int>::max());

  // Drawing
  define(DefRasterFormat, "DefRasterFormat", PreferencesItemType::String, std::wstring(L"tif"));
  define(DefLevelType, "DefLevelType", PreferencesItemType::Int, TZP_XSHLEVEL);
  define(DefAssistantType, "DefAssistantType", PreferencesItemType::String, std::wstring(L""));
  define(newLevelSizeToCameraSizeEnabled, "newLevelSizeToCameraSizeEnabled",
         PreferencesItemType::Bool, false);
  define(DefLevelWidth, "DefLevelWidth", PreferencesItemType::Double,
         TCamera().getSize().lx, 0.1, std::numeric_limits<double>::max());
  define(DefLevelHeight, "DefLevelHeight", PreferencesItemType::Double,
         TCamera().getSize().ly, 0.1, std::numeric_limits<double>::max());
  define(DefLevelDpi, "DefLevelDpi", PreferencesItemType::Double, TCamera().getDpi().x,
         0.1, std::numeric_limits<double>::max());

  define(EnableAutocreation, "EnableAutocreation", PreferencesItemType::Bool, true);
  define(NumberingSystem, "NumberingSystem", PreferencesItemType::Int, 0);  // Incremental
  define(EnableAutoStretch, "EnableAutoStretch", PreferencesItemType::Bool, true);
  define(EnableCreationInHoldCells, "EnableCreationInHoldCells",
         PreferencesItemType::Bool, true);
  define(EnableAutoRenumber, "EnableAutoRenumber", PreferencesItemType::Bool, true);

  define(vectorSnappingTarget, "vectorSnappingTarget", PreferencesItemType::Int,
         static_cast<int>(SnapAll));
  define(saveUnpaintedInCleanup, "saveUnpaintedInCleanup", PreferencesItemType::Bool,
         true);
  define(minimizeSaveboxAfterEditing, "minimizeSaveboxAfterEditing",
         PreferencesItemType::Bool, true);
  define(useNumpadForSwitchingStyles, "useNumpadForSwitchingStyles",
         PreferencesItemType::Bool, true);
  define(downArrowInLevelStripCreatesNewFrame,
         "downArrowInLevelStripCreatesNewFrame", PreferencesItemType::Bool, true);
  define(keepFillOnVectorSimplify, "keepFillOnVectorSimplify", PreferencesItemType::Bool,
         true);
  define(useHigherDpiOnVectorSimplify, "useHigherDpiOnVectorSimplify",
         PreferencesItemType::Bool, false);

  // Tools
  define(compressInputEvents, "compressInputEvents", PreferencesItemType::Bool, true);
  define(FillOnlysavebox, "FillOnlysavebox", PreferencesItemType::Bool, false);
  define(DefRegionWithPaint, "FillDefRegionWithPaint", PreferencesItemType::Bool, true);
  define(ReferFillPrevailing, "ReferFillPrevailing", PreferencesItemType::Bool, false);
  define(multiLayerStylePickerEnabled, "multiLayerStylePickerEnabled",
         PreferencesItemType::Bool, false);
  define(cursorBrushType, "cursorBrushType", PreferencesItemType::String, std::wstring(L"Small"));
  define(cursorBrushStyle, "cursorBrushStyle", PreferencesItemType::String, std::wstring(L"Default"));
  define(cursorOutlineEnabled, "cursorOutlineEnabled", PreferencesItemType::Bool, true);
  define(useStrokeEndCursor, "useStrokeEndCursor", PreferencesItemType::Bool, false);
  define(levelBasedToolsDisplay, "levelBasedToolsDisplay", PreferencesItemType::Int,
         0);  // Default
  define(useCtrlAltToResizeBrush, "useCtrlAltToResizeBrush", PreferencesItemType::Bool,
         true);
  define(clickTwiceToCreateArcs, "clickTwiceToCreateArcs", PreferencesItemType::Bool,
         true);
  define(tempToolSwitchTimer, "tempToolSwitchTimer", PreferencesItemType::Int, 500, 1,
         std::numeric_limits<int>::max());
  define(animateToolHandleSize, "animateToolHandleSize", PreferencesItemType::Double, 1.0,
         0.01, 6.0);
  define(animateToolColor, "animateToolColor", PreferencesItemType::Color,
         TPixel32(250, 127, 240));
  // The Preferences dialog updates both keys together. Advanced users may set
  // these command IDs independently in preferences.ini.
  define(defaultStartupTool, "defaultStartupTool", PreferencesItemType::String,
         std::wstring(L"T_Hand"));
  define(defaultNewSceneTool, "defaultNewSceneTool", PreferencesItemType::String,
         std::wstring(L"T_Hand"));

  // Xsheet
  define(xsheetLayoutPreference, "xsheetLayoutPreference", PreferencesItemType::String,
         std::wstring(L"Classic-revised"));
  define(xsheetStep, "xsheetStep", PreferencesItemType::Int, 10, 0,
         std::numeric_limits<int>::max());
  define(xsheetAutopanEnabled, "xsheetAutopanEnabled", PreferencesItemType::Bool, true);
  define(alwaysDragFrameCell, "alwaysDragFrameCell", PreferencesItemType::Bool, false);
  define(DragCellsBehaviour, "DragCellsBehaviour", PreferencesItemType::Int,
         1);  // Cells and Column Data
  define(deleteCommandBehavior, "deleteCommandBehavior", PreferencesItemType::Int,
         0);  // Clear Cell / Frame
  define(pasteCellsBehavior, "pasteCellsBehavior", PreferencesItemType::Int,
         0);  // Insert paste whole cell data
  define(ignoreAlphaonColumn1Enabled, "ignoreAlphaonColumn1Enabled",
         PreferencesItemType::Bool, false);
  define(showKeyframesOnXsheetCellArea, "showKeyframesOnXsheetCellArea",
         PreferencesItemType::Bool, true);
  define(showXsheetCameraColumn, "showXsheetCameraColumn", PreferencesItemType::Bool,
         true);
  define(useArrowKeyToShiftCellSelection, "useArrowKeyToShiftCellSelection",
         PreferencesItemType::Bool, true);
  define(
      cellInputMethod, "cellInputMethod", PreferencesItemType::Int,
      1);  // Input by Double click only; Input by numpad; Input by Single Click
  define(shortcutCommandsWhileRenamingCellEnabled,
         "shortcutCommandsWhileRenamingCellEnabled", PreferencesItemType::Bool, false);
  define(showXSheetToolbar, "showXSheetToolbar", PreferencesItemType::Bool, true);
  define(showXsheetBreadcrumbs, "showXsheetBreadcrumbs", PreferencesItemType::Bool,
         false);
  define(expandFunctionHeader, "expandFunctionHeader", PreferencesItemType::Bool, false);
  define(showColumnNumbers, "showColumnNumbers", PreferencesItemType::Bool, false);
  define(unifyColumnVisibilityToggles, "unifyColumnVisibilityToggles",
         PreferencesItemType::Bool, false);
  define(parentColorsInXsheetColumn, "parentColorsInXsheetColumn",
         PreferencesItemType::Bool, false);
  define(highlightLineEverySecond, "highlightLineEverySecond", PreferencesItemType::Bool,
         false);
  define(syncLevelRenumberWithXsheet, "syncLevelRenumberWithXsheet",
         PreferencesItemType::Bool, true);
  define(currentTimelineEnabled, "currentTimelineEnabled", PreferencesItemType::Bool,
         true);
  define(currentColumnColor, "currentColumnColor", PreferencesItemType::Color,
         TPixel32::Yellow);
  define(customCurrentCellColorEnabled, "customCurrentCellColorEnabled",
         PreferencesItemType::Bool, false);
  define(currentCellColor, "currentCellColor", PreferencesItemType::Color,
         TPixel32::Cyan);
  define(customCurrentColumnOutlineColorEnabled,
         "customCurrentColumnOutlineColorEnabled", PreferencesItemType::Bool, false);
  define(currentColumnOutlineColor, "currentColumnOutlineColor",
         PreferencesItemType::Color, TPixel32(105, 168, 223));
  define(levelNameDisplayType, "levelNameDisplayType", PreferencesItemType::Int,
         0);  // default
  define(showFrameNumberWithLetters, "showFrameNumberWithLetters",
         PreferencesItemType::Bool, false);
  // This option will do the following:
  // - When setting a cell in the empty column, level name will be copied to the
  // column name
  // - Typing the cell without level name in the empty column will try to use a
  // level with the same name as the column The behavior may be changed in the
  // future development.
  define(linkColumnNameWithLevel, "linkColumnNameWithLevel", PreferencesItemType::Bool,
         false);

  // Animation
  define(keyframeType, "keyframeType", PreferencesItemType::Int, 2);  // Linear
  define(animationStep, "animationStep", PreferencesItemType::Int, 1, 1, 500);
  define(modifyExpressionOnMovingReferences,
         "modifyExpressionOnMovingReferences", PreferencesItemType::Bool, false);

  // Preview
  define(blanksCount, "blanksCount", PreferencesItemType::Int, 0, 0, 1000);
  define(blankColor, "blankColor", PreferencesItemType::Color, TPixel32::White);
  define(rewindAfterPlayback, "rewindAfterPlayback", PreferencesItemType::Bool, true);
  define(shortPlayFrameCount, "shortPlayFrameCount", PreferencesItemType::Int, 8, 1, 100);
  define(previewAlwaysOpenNewFlip, "previewAlwaysOpenNewFlip", PreferencesItemType::Bool,
         false);
  define(fitToFlipbookWhenPreview, "fitToFlipbookWhenPreview", PreferencesItemType::Bool,
         false);
  define(generatedMovieViewEnabled, "generatedMovieViewEnabled",
         PreferencesItemType::Bool, true);

  // Onion Skin
  define(onionSkinEnabled, "onionSkinEnabled", PreferencesItemType::Bool, true);
  define(onionPaperThickness, "onionPaperThickness", PreferencesItemType::Int, 50, 0,
         100);
  define(backOnionColor, "backOnionColor", PreferencesItemType::Color, TPixel32::Red);
  define(frontOnionColor, "frontOnionColor", PreferencesItemType::Color,
         TPixel32::Green);
  define(onionInksOnly, "onionInksOnly", PreferencesItemType::Bool, false);
  define(onionSkinDuringPlayback, "onionSkinDuringPlayback", PreferencesItemType::Bool,
         false);
  define(useOnionColorsForShiftAndTraceGhosts,
         "useOnionColorsForShiftAndTraceGhosts", PreferencesItemType::Bool, true);
  define(animatedGuidedDrawing, "animatedGuidedDrawing", PreferencesItemType::Int,
         0);  // Arrow Markers

  // Colors
  define(viewerBGColor, "viewerBGColor", PreferencesItemType::Color,
         TPixel32(128, 128, 128));
  define(tableColor, "tableColor", PreferencesItemType::Color, TPixel32(153, 166, 179));
  define(previewBGColor, "previewBGColor", PreferencesItemType::Color,
         TPixel32(64, 64, 64));
  define(levelEditorBoxColor, "levelEditorBoxColor", PreferencesItemType::Color,
         TPixel32(128, 128, 128));
  define(chessboardColor1, "chessboardColor1", PreferencesItemType::Color,
         TPixel32(180, 180, 180));
  define(chessboardColor2, "chessboardColor2", PreferencesItemType::Color,
         TPixel32(230, 230, 230));
  define(transpCheckInkOnWhite, "transpCheckInkOnWhite", PreferencesItemType::Color,
         TPixel32::Black);
  define(transpCheckInkOnBlack, "transpCheckInkOnBlack", PreferencesItemType::Color,
         TPixel32::White);
  define(transpCheckPaint, "transpCheckPaint", PreferencesItemType::Color,
         TPixel32(127, 127, 127));
  define(inkCheckColor, "inkCheckColor", PreferencesItemType::Color, TPixel32::Red);
  define(ink1CheckColor, "ink1CheckColor", PreferencesItemType::Color, TPixel32::Red);
  define(paintCheckColor, "paintCheckColor", PreferencesItemType::Color,
         TPixel32::Red);

  // Version Control
  define(SVNEnabled, "SVNEnabled", PreferencesItemType::Bool, false);
  define(automaticSVNFolderRefreshEnabled, "automaticSVNFolderRefreshEnabled",
         PreferencesItemType::Bool, true);
  // off: NextToonz has no release address of its own yet, and asks nobody
  // (MainWindow::checkForUpdates; decision of 2026-12-25, question 4)
  define(latestVersionCheckEnabled, "latestVersionCheckEnabled",
         PreferencesItemType::Bool, false);

  // Touch / Tablet Settings
  define(winInkEnabled, "winInkEnabled", PreferencesItemType::Bool, false);
  // This option will be shown & available only when WITH_WINTAB is defined
  define(useQtNativeWinInk, "useQtNativeWinInk", PreferencesItemType::Bool, false);

  // Others (not appearing in the popup)
  // Tape Tool: 0 = ask, 1 = continue, 2 = cancel.
  define(tapeToolFillRiskPolicy, "tapeToolFillRiskPolicy", PreferencesItemType::Int, 0);
  // Shortcut popup settings
  define(shortcutPreset, "shortcutPreset", PreferencesItemType::String, std::wstring(L"defopentoonz"));
  // Viewer context menu
  define(guidedDrawingType, "guidedDrawingType", PreferencesItemType::Int, 0);  // Off
  define(guidedAutoInbetween, "guidedAutoInbetween", PreferencesItemType::Bool,
         false);  // Off
  define(guidedInterpolationType, "guidedInterpolationType", PreferencesItemType::Int,
         1);  // Linear
#if defined(MACOSX) && defined(__LP64__)
  // OSX shared memory settings
  // The shared memory of tipc (macOS), unused since step 13b: still read,
  // and kept in the file as they were.
  define(shmmax, "shmmax", PreferencesItemType::Int, -1);
  define(shmseg, "shmseg", PreferencesItemType::Int, -1);
  define(shmall, "shmall", PreferencesItemType::Int, -1);
  define(shmmni, "shmmni", PreferencesItemType::Int, -1);
#endif
}

//-----------------------------------------------------------------

void Preferences::define(PreferencesItemId id, const std::string &idString,
                         PreferencesItemType type,
                         const PreferencesValue &defaultValue,
                         const PreferencesValue &min,
                         const PreferencesValue &max) {
  Item item;
  item.idString = idString;
  item.type     = type;
  item.value    = coerced(type, defaultValue);
  item.min      = coerced(type, min);
  item.max      = coerced(type, max);

  // Load value
  const TKeyValueStore &s = *m_settings;
  const std::string &key  = idString;
  switch (type) {
  case PreferencesItemType::Bool:
    if (s.contains(key) && s.canConvert(key, VT::Bool))
      item.value = s.boolValue(key, false);
    break;
  case PreferencesItemType::Int:
    // the text is kept: it is what was read (and what is written back)
    if (s.contains(key) && s.canConvert(key, VT::Int)) {
      item.value   = s.intValue(key, 0);
      item.hasText = true;
      item.text    = s.stringValue(key);
    }
    break;
  case PreferencesItemType::Double:
    if (s.contains(key) && s.canConvert(key, VT::Double)) {
      item.value   = s.doubleValue(key, 0);
      item.hasText = true;
      item.text    = s.stringValue(key);
    }
    break;
  case PreferencesItemType::String:
    if (s.contains(key) && s.canConvert(key, VT::String))
      item.value = s.stringValue(key);
    break;
  case PreferencesItemType::Size:  // Used in iconSize
    if (s.contains(key) && s.canConvert(key, VT::Size))
      item.value = s.sizeValue(key, std::get<TDimension>(item.value));
    // To keep compatibility with older versions
    else if (s.contains(key + "X")) {
      TDimension size = std::get<TDimension>(item.value);
      size.lx         = s.intValue(key + "X", size.lx);
      size.ly         = s.intValue(key + "Y", size.ly);
      item.value      = size;
    }
    break;
  case PreferencesItemType::Color:
    if (s.contains(key)) {
      TPixel32 color;
      // a value of fewer than four numbers keeps the default (issue 88)
      if (stringToColor(s.stringValue(key), color)) item.value = color;
    }
    // Following two conditions are to keep compatibility with older versions
    else if (s.contains(key + "_R")) {
      TPixel32 color = std::get<TPixel32>(item.value);
      color.r = clampedComponent(s.intValue(key + "_R", color.r));
      color.g = clampedComponent(s.intValue(key + "_G", color.g));
      color.b = clampedComponent(s.intValue(key + "_B", color.b));
      color.m = clampedComponent(s.intValue(key + "_M", color.m));
      item.value = color;
    } else if (s.contains(key + ".r")) {
      TPixel32 color = std::get<TPixel32>(item.value);
      color.r = clampedComponent(s.intValue(key + ".r", color.r));
      color.g = clampedComponent(s.intValue(key + ".g", color.g));
      color.b = clampedComponent(s.intValue(key + ".b", color.b));
      color.m = 255;
      item.value = color;
    }
    break;
  case PreferencesItemType::StringMap:  // Used in colorCalibrationLutPaths
    if (s.contains(key) && s.canConvert(key, VT::StringMap))
      item.value = s.stringMapValue(key);
    break;
  }

  m_items[id] = item;
}

//-----------------------------------------------------------------

void Preferences::setCallBack(const PreferencesItemId id, OnEditedFunc func) {
  assert(m_items.count(id));
  m_items[id].onEditedFunc = func;
}

//-----------------------------------------------------------------

void Preferences::resolveCompatibility() {
  const TKeyValueStore &s = *m_settings;
  // Autocreation type is divided into "EnableAutocreation" and
  // "NumberingSystem"
  if (s.contains("AutocreationType") && !s.contains("EnableAutocreation")) {
    int type = s.intValue("AutocreationType", 0);
    switch (type) {
    case 0:  // Former "Disabled"
      setValue(EnableAutocreation, false);
      break;
    case 1:  // Former "Enabled"
      setValue(EnableAutocreation, true);
      setValue(NumberingSystem, 0);  // Set numbering system to "Incremental"
      break;
    case 2:  // Former "Use Xsheet as Animation Sheet"
      setValue(EnableAutocreation, true);
      setValue(NumberingSystem, 1);
      break;
    }
  }
  // "levelNameOnEachMarkerEnabled" is changed to "levelNameDisplayType", adding
  // a new option
  if (s.contains("levelNameOnEachMarkerEnabled") &&
      !s.contains("levelNameDisplayType")) {
    if (s.boolValue("levelNameOnEachMarkerEnabled",
                    false))  // Show level name on each marker
      setValue(levelNameDisplayType, ShowLevelNameOnEachMarker);
    else  // Default (level name on top of each cell block)
      setValue(levelNameDisplayType, ShowLevelName_Default);
  }
  // "scanLevelType" is changed to "DefRasterFormat", enabling to specify
  // default format for both the Scan and the Raster levels.
  if (s.contains("scanLevelType") && !s.contains("DefRasterFormat")) {
    setValue(DefRasterFormat, s.stringValue("scanLevelType"));
  }
  // "initialLoadTlvCachingBehavior" is changed to "rasterLevelCachingBehavior"
  // Now this setting also applies to raster levels (previously only Toonz
  // raster levels). It also applies to any operation that loads a level, such
  // as loading scene or loading a recent level.
  if (s.contains("initialLoadTlvCachingBehavior") &&
      !s.contains("rasterLevelCachingBehavior")) {
    setValue(rasterLevelCachingBehavior,
             s.intValue("initialLoadTlvCachingBehavior", 0));
  }
  // "inputCellsWithoutDoubleClicking" is changed to "cellInputMethod", adding a
  // new default option "Input by Numpad". If the conventional option is
  // activated, set the new option to "Input by Single Click" to keep
  // compatibility.
  if (s.contains("inputCellsWithoutDoubleClickingEnabled") &&
      !s.contains("cellInputMethod")) {
    if (s.boolValue("inputCellsWithoutDoubleClickingEnabled", false) == true)
      setValue(cellInputMethod, 2);
  }
}

//-----------------------------------------------------------------

bool Preferences::hasItem(const PreferencesItemId id) const {
  return m_items.count(id) != 0;
}

const Preferences::Item &Preferences::item(const PreferencesItemId id) const {
  auto it = m_items.find(id);
  assert(it != m_items.end());
  return it->second;
}

PreferencesItemType Preferences::getItemType(const PreferencesItemId id) const {
  return item(id).type;
}

std::string Preferences::getItemIdString(const PreferencesItemId id) const {
  return item(id).idString;
}

//-----------------------------------------------------------------

bool Preferences::getBoolValue(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return false;
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::Bool);
  if (i.type != PreferencesItemType::Bool) return false;
  return std::get<bool>(i.value);
}

//-----------------------------------------------------------------

int Preferences::getIntValue(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return -1;
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::Int);
  if (i.type != PreferencesItemType::Int) return -1;
  return std::get<int>(i.value);
}

//-----------------------------------------------------------------

double Preferences::getDoubleValue(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return -1.0;
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::Double);
  if (i.type != PreferencesItemType::Double) return -1.0;
  return std::get<double>(i.value);
}

//-----------------------------------------------------------------

std::wstring Preferences::getStringValueW(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return std::wstring();
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::String);
  if (i.type != PreferencesItemType::String) return std::wstring();
  return std::get<std::wstring>(i.value);
}

//-----------------------------------------------------------------

TPixel Preferences::getColorValue(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return TPixel();
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::Color);
  if (i.type != PreferencesItemType::Color) return TPixel();
  return std::get<TPixel32>(i.value);
}

//-----------------------------------------------------------------

TDimension Preferences::getSizeValue(const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return TDimension();
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::Size);
  if (i.type != PreferencesItemType::Size) return TDimension();
  return std::get<TDimension>(i.value);
}

//-----------------------------------------------------------------

PreferencesStringMap Preferences::getStringMapValue(
    const PreferencesItemId id) const {
  assert(hasItem(id));
  if (!hasItem(id)) return PreferencesStringMap();
  const Item &i = item(id);
  assert(i.type == PreferencesItemType::StringMap);
  if (i.type != PreferencesItemType::StringMap) return PreferencesStringMap();
  return std::get<PreferencesStringMap>(i.value);
}

//-----------------------------------------------------------------
// saveToFile is true by default, becomes false when dragging color field
void Preferences::setItemValue(const PreferencesItemId id,
                               const PreferencesValue &value,
                               const std::wstring *text, bool saveToFile) {
  assert(hasItem(id));
  if (!hasItem(id)) return;
  Item &i                 = m_items[id];
  const bool valueChanged = !(i.value == value);
  i.value                 = value;
  i.hasText               = text != nullptr;
  i.text                  = text ? *text : std::wstring();
  if (saveToFile) writeItem(i);

  // Execute callback
  if (i.onEditedFunc) (this->*(i.onEditedFunc))();
  if (valueChanged && id == FillOnlysavebox)
    notify(Event::FillOnlySaveboxChanged, std::get<bool>(value));
}

// As Preferences wrote each kind of item to QSettings before step 15c.
void Preferences::writeItem(const Item &i) {
  TKeyValueStore &s      = *m_settings;
  const std::string &key = i.idString;
  switch (i.type) {
  case PreferencesItemType::Color:  // Write in human-readable format
    s.setStringValue(key, colorToString(std::get<TPixel32>(i.value)));
    break;
  case PreferencesItemType::Bool:  // Write 1/0 instead of true/false
    s.setStringValue(key, std::get<bool>(i.value) ? L"1" : L"0");
    break;
  case PreferencesItemType::Int:
    if (i.hasText)
      s.setStringValue(key, i.text);
    else
      s.setIntValue(key, std::get<int>(i.value));
    break;
  case PreferencesItemType::Double:
    if (i.hasText)
      s.setStringValue(key, i.text);
    else
      s.setDoubleValue(key, std::get<double>(i.value));
    break;
  case PreferencesItemType::String:
    s.setStringValue(key, std::get<std::wstring>(i.value));
    break;
  case PreferencesItemType::Size:
    s.setSizeValue(key, std::get<TDimension>(i.value));
    break;
  case PreferencesItemType::StringMap:
    s.setStringMapValue(key, std::get<PreferencesStringMap>(i.value));
    break;
  }
}

//-----------------------------------------------------------------
// The typed setters. A value of another type than the item's is taken as
// QVariant took it, for the combinations the program uses.

void Preferences::setValue(const PreferencesItemId id, bool value,
                           bool saveToFile) {
  switch (getItemType(id)) {
  case PreferencesItemType::Bool:
    setItemValue(id, value, nullptr, saveToFile);
    break;
  case PreferencesItemType::Int: {  // QVariant(bool): "true", 1
    const std::wstring text = value ? L"true" : L"false";
    setItemValue(id, int(value), &text, saveToFile);
  } break;
  case PreferencesItemType::String:
    setItemValue(id, std::wstring(value ? L"true" : L"false"), nullptr,
                 saveToFile);
    break;
  default:
    assert(!"Preferences::setValue: a bool for this item");
  }
}

void Preferences::setValue(const PreferencesItemId id, int value,
                           bool saveToFile) {
  switch (getItemType(id)) {
  case PreferencesItemType::Int:
    setItemValue(id, value, nullptr, saveToFile);
    break;
  case PreferencesItemType::Bool:
    setItemValue(id, value != 0, nullptr, saveToFile);
    break;
  case PreferencesItemType::Double:  // an int writes the same text
    setItemValue(id, double(value), nullptr, saveToFile);
    break;
  case PreferencesItemType::String:
    setItemValue(id, std::to_wstring(value), nullptr, saveToFile);
    break;
  default:
    assert(!"Preferences::setValue: an int for this item");
  }
}

void Preferences::setValue(const PreferencesItemId id, double value,
                           bool saveToFile) {
  switch (getItemType(id)) {
  case PreferencesItemType::Double:
    setItemValue(id, value, nullptr, saveToFile);
    break;
  case PreferencesItemType::Bool:
    setItemValue(id, value != 0, nullptr, saveToFile);
    break;
  default:
    assert(!"Preferences::setValue: a double for this item");
  }
}

void Preferences::setValue(const PreferencesItemId id,
                           const std::wstring &value, bool saveToFile) {
  switch (getItemType(id)) {
  case PreferencesItemType::String:
    setItemValue(id, value, nullptr, saveToFile);
    break;
  case PreferencesItemType::Int:  // the text as given, read as an int
    setItemValue(id, toIntAsQString(value), &value, saveToFile);
    break;
  default:
    assert(!"Preferences::setValue: a string for this item");
  }
}

void Preferences::setValue(const PreferencesItemId id, const char *value,
                           bool saveToFile) {
  setValue(id, ::to_wstring(std::string(value)), saveToFile);
}

void Preferences::setValue(const PreferencesItemId id, const TPixel32 &value,
                           bool saveToFile) {
  assert(getItemType(id) == PreferencesItemType::Color);
  setItemValue(id, value, nullptr, saveToFile);
}

void Preferences::setValue(const PreferencesItemId id,
                           const TDimension &value, bool saveToFile) {
  assert(getItemType(id) == PreferencesItemType::Size);
  setItemValue(id, value, nullptr, saveToFile);
}

//-----------------------------------------------------------------

void Preferences::enableAutosave() {
  bool autoSaveOn = getBoolValue(autosaveEnabled);
  if (autoSaveOn)
    notify(Event::StartAutoSave);
  else
    notify(Event::StopAutoSave);
}

//-----------------------------------------------------------------

void Preferences::setAutosavePeriod() {
  notify(Event::StopAutoSave);
  notify(Event::StartAutoSave);
  notify(Event::AutoSavePeriodChanged);
}

//-----------------------------------------------------------------


//-----------------------------------------------------------------

void Preferences::setUndoMemorySize() {
  int memorySize = getIntValue(undoMemorySize);
  TUndoManager::manager()->setUndoMemorySize(memorySize);
}

//-----------------------------------------------------------------

void Preferences::setPixelsOnly() {
  bool pixelSelected = getBoolValue(pixelsOnly);
  if (pixelSelected)
    storeOldUnits();
  else
    resetOldUnits();
}

//-----------------------------------------------------------------

void Preferences::setUnits() {
  std::string units = ::to_string(getStringValueW(linearUnits));
  setCurrentUnits("length", units);
  setCurrentUnits("length.x", units);
  setCurrentUnits("length.y", units);
  setCurrentUnits("length.lx", units);
  setCurrentUnits("length.ly", units);
  setCurrentUnits("fxLength", units);
  setCurrentUnits("pippo", units);
}

//-----------------------------------------------------------------

void Preferences::setCameraUnits() {
  std::string units = ::to_string(getStringValueW(cameraUnits));
  setCurrentUnits("camera.lx", units);
  setCurrentUnits("camera.ly", units);
}

//-----------------------------------------------------------------

void Preferences::setRasterBackgroundColor() {
  TPixel color = getColorValue(rasterBackgroundColor);
  TImageWriter::setBackgroundColor(color);
}

//-----------------------------------------------------------------

void Preferences::storeOldUnits() {
  std::wstring linearU = getStringValueW(linearUnits);
  if (linearU != L"pixel") setValue(oldUnits, linearU);
  std::wstring cameraU = getStringValueW(cameraUnits);
  if (cameraU != L"pixel") setValue(oldCameraUnits, cameraU);
}

//-----------------------------------------------------------------

void Preferences::resetOldUnits() {
  std::wstring oldLinearU = getStringValueW(oldUnits);
  std::wstring oldCameraU = getStringValueW(oldCameraUnits);
  if (oldLinearU != L"" && oldCameraU != L"") {
    setValue(linearUnits, oldLinearU);
    setValue(cameraUnits, oldCameraU);
  }
}

//-----------------------------------------------------------------

std::wstring Preferences::getCurrentLanguageW() const {
  std::wstring lang = getStringValueW(CurrentLanguageName);
  if (std::find(m_languageList.begin(), m_languageList.end(), lang) !=
      m_languageList.end())
    return lang;
  // If no valid option selected, then return English
  return m_languageList[0];
}

//-----------------------------------------------------------------

void Preferences::setPrecompute(bool enabled) { m_precompute = enabled; }

//-----------------------------------------------------------------

int Preferences::addLevelFormat(const LevelFormat &format) {
  LevelFormatVector::iterator lft = m_levelFormats.insert(
      std::upper_bound(m_levelFormats.begin(), m_levelFormats.end(), format,
                       formatLess),
      format);

  int formatIdx = static_cast<int>(
      lft - m_levelFormats.begin());  // Must be disjoint from the instruction
                                      // above, since operator-'s param
                                      // evaluation order is unspecified
  _setValue(*m_settings, m_levelFormats);

  return formatIdx;
}

//-----------------------------------------------------------------

void Preferences::removeLevelFormat(int formatIdx) {
  assert(0 <= formatIdx && formatIdx < static_cast<int>(m_levelFormats.size()));
  m_levelFormats.erase(m_levelFormats.begin() + formatIdx);

  _setValue(*m_settings, m_levelFormats);
}

//-----------------------------------------------------------------

const Preferences::LevelFormat &Preferences::levelFormat(int formatIdx) const {
  assert(0 <= formatIdx && formatIdx < static_cast<int>(m_levelFormats.size()));
  return m_levelFormats[formatIdx];
}

//-----------------------------------------------------------------

int Preferences::levelFormatsCount() const {
  return static_cast<int>(m_levelFormats.size());
}

//-----------------------------------------------------------------

int Preferences::matchLevelFormat(const TFilePath &fp) const {
  LevelFormatVector::const_iterator lft = std::find_if(
      m_levelFormats.begin(), m_levelFormats.end(),
      [&fp](const LevelFormat &format) { return format.matches(fp); });

  return (lft != m_levelFormats.end())
             ? static_cast<int>(lft - m_levelFormats.begin())
             : -1;
}

//-----------------------------------------------------------------

void Preferences::setColorCalibrationLutPathW(const std::wstring &monitorName,
                                              const std::wstring &path) {
  PreferencesStringMap lutPathMap = getStringMapValue(colorCalibrationLutPaths);
  lutPathMap[monitorName]         = path;
  setItemValue(colorCalibrationLutPaths, lutPathMap, nullptr, true);
}

//-----------------------------------------------------------------

std::wstring Preferences::getColorCalibrationLutPathW(
    const std::wstring &monitorName) const {
  const PreferencesStringMap lutPathMap =
      getStringMapValue(colorCalibrationLutPaths);
  auto it = lutPathMap.find(monitorName);
  return it == lutPathMap.end() ? std::wstring() : it->second.value_or(L"");
}
