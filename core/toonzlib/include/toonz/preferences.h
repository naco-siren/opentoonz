#pragma once

#ifndef PREFERENCES_H
#define PREFERENCES_H

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

// TnzCore includes
#include "tcommon.h"
#include "tgeometry.h"
#include "tpixel.h"
#include "tfilepath.h"
#include "tlistenerlist.h"

// TnzLib includes
#include "toonz/levelproperties.h"
#include "toonz/preferencesitemids.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//==============================================================
//    Forward declarations
//==============================================================

class TKeyValueStore;

// The interface's view of the preferences (Qt types): the members that
// take or give them are declared here and defined in preferences_qt.cpp,
// which only the build with Qt compiles (step 15c of
// doc/nexttoonz_core_noqt.md, the way of step 4).
class QString;
class QStringList;
class QVariant;
class QColor;
class QSize;
template <class Key, class T>
class QMap;
class PreferencesItem;  // toonz/preferencesitem.h

//**********************************************************************************
//    Preferences  declaration
//**********************************************************************************

class Preferences;
typedef void (Preferences::*OnEditedFunc)();

//! The kind of value a preference item holds (what QMetaType's Bool, Int,
//! Double, QString, QColor, QSize and QVariantMap were before step 15c).
enum class PreferencesItemType { Bool, Int, Double, String, Color, Size, StringMap };

//! A value of a preference item, of the item's type.
//! (a map of strings: TKeyValueStore::StringMap, std::nullopt for Qt's null
//! string)
typedef std::map<std::wstring, std::optional<std::wstring>>
    PreferencesStringMap;
typedef std::variant<bool, int, double, std::wstring, TPixel32, TDimension,
                     PreferencesStringMap>
    PreferencesValue;

class DVAPI Preferences final  // singleton
{
public:
  struct DVAPI LevelFormat {
    std::wstring m_name;  //!< Name displayed for the format.
    //! The paths of the format: a regular expression, matched
    //! case-insensitively; the first match must span the whole path.
    std::wstring m_pathFormat;
    LevelOptions m_options;  //!< Options associated to levels in the format.
    int m_priority;  //!< <TT>[default: 1]</TT> Priority value for the format.
    //!  Higher priority means that the format is matched first.
  public:
    LevelFormat(const std::wstring &name = std::wstring())
        : m_name(name), m_pathFormat(L".*"), m_priority(1) {}

    //! With the matcher the program set (the desktop's is
    //! QRegularExpression: PCRE), else with std::regex (ECMAScript); a
    //! pattern the engine cannot compile matches nothing (decision Q15-C).
    bool matches(const TFilePath &fp) const;
  };

  //! The core's own matching (std::regex, ECMAScript, case-insensitive, from
  //! the first character, spanning the whole path); public so that the tests
  //! compare it with the desktop's.
  static bool matchesWithStdRegex(const std::wstring &pattern,
                                  const std::wstring &path);

  //! Returns the matcher it replaces; nullptr, the core's own.
  typedef bool (*LevelFormatMatcher)(const std::wstring &pattern,
                                     const std::wstring &path);
  static LevelFormatMatcher setLevelFormatMatcher(LevelFormatMatcher matcher);

  enum ColumnIconLoadingPolicy {
    LoadAtOnce,  /**< it tells to load and display column icon
                            \b at \b once when the scene is opened;      */
    LoadOnDemand /**< it tells to load display icon \b on
                            \b demand (generally by clicking on the column
                    header)     */
  };

  enum SnappingTarget { SnapStrokes, SnapGuides, SnapAll };

  enum PathAliasPriority {
    ProjectFolderAliases = 0,
    SceneFolderAlias,
    ProjectFolderOnly,
    AutoByScene
  };

  enum FunctionEditorToggle {
    ShowGraphEditorInPopup = 0,
    ShowFunctionSpreadsheetInPopup,
    ToggleBetweenGraphAndSpreadsheet
  };

  enum LevelNameDisplayType {
    ShowLevelName_Default = 0,
    ShowLevelNameOnEachMarker,
    ShowLevelNameOnColumnHeader
  };

  //--- callbacks
  // General
  void enableAutosave();
  void setAutosavePeriod();
  void setUndoMemorySize();
  // Interface
  void setPixelsOnly();
  void setUnits();
  void setCameraUnits();
  // Saving
  void setRasterBackgroundColor();

public:
  static Preferences *instance();

  //! Writes what was set to the file now (TKeyValueStore::sync): for a
  //! program whose store does not do so by itself, as QSettings does.
  void save();

  //! Whether the item is defined (some are only on some platforms).
  bool hasItem(const PreferencesItemId id) const;
  PreferencesItemType getItemType(const PreferencesItemId id) const;
  //! The name of the item's key in the file.
  std::string getItemIdString(const PreferencesItemId id) const;

  bool getBoolValue(const PreferencesItemId id) const;
  int getIntValue(const PreferencesItemId id) const;
  double getDoubleValue(const PreferencesItemId id) const;
  std::wstring getStringValueW(const PreferencesItemId id) const;
  TPixel getColorValue(const PreferencesItemId id) const;
  TDimension getSizeValue(const PreferencesItemId id) const;
  PreferencesStringMap getStringMapValue(const PreferencesItemId id) const;

  //! Sets an item to a value of its type (an int to a double item too) and,
  //! with saveToFile, writes it to the file; then runs the item's callback.
  void setValue(const PreferencesItemId id, bool value, bool saveToFile = true);
  void setValue(const PreferencesItemId id, int value, bool saveToFile = true);
  void setValue(const PreferencesItemId id, double value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const std::wstring &value,
                bool saveToFile = true);
  //! UTF-8 (so that a literal is not taken for a bool)
  void setValue(const PreferencesItemId id, const char *value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const TPixel32 &value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const TDimension &value,
                bool saveToFile = true);

  // --- the interface's (Qt) view: preferences_qt.cpp
  //! The item as the preferences popup shows it (QMetaType, QVariants).
  PreferencesItem getItem(const PreferencesItemId id) const;
  QString getStringValue(const PreferencesItemId id) const;
  //! Writes the value as it is given, as Preferences always did: text as
  //! text, an int as an int...; the item reads it as its type.
  void setValue(const PreferencesItemId id, const QVariant &value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const QString &value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const QColor &value,
                bool saveToFile = true);
  void setValue(const PreferencesItemId id, const QSize &value,
                bool saveToFile = true);

  // General settings  tab
  bool isDefaultViewerEnabled() const {
    return getBoolValue(defaultViewerEnabled);
  }
  bool isRasterOptimizedMemory() const {
    return getBoolValue(rasterOptimizedMemory);
  }
  bool isAutosaveEnabled() const { return getBoolValue(autosaveEnabled); }
  int getAutosavePeriod() const {
    return getIntValue(autosavePeriod);
  }  // minutes
  bool isAutosaveSceneEnabled() const {
    return getBoolValue(autosaveSceneEnabled);
  }
  bool isAutosaveOtherFilesEnabled() const {
    return getBoolValue(autosaveOtherFilesEnabled);
  }
  bool isStartupPopupEnabled() { return getBoolValue(startupPopupEnabled); }
  int getUndoMemorySize() const { return getIntValue(undoMemorySize); }
  int getDefaultTaskChunkSize() const { return getIntValue(taskchunksize); }
  bool isReplaceAfterSaveLevelAsEnabled() const {
    return getBoolValue(replaceAfterSaveLevelAs);
  }
  bool isBackupEnabled() const { return getBoolValue(backupEnabled); }
  int getBackupKeepCount() { return getIntValue(backupKeepCount); }
  bool isSceneNumberingEnabled() const {
    return getBoolValue(sceneNumberingEnabled);
  }
  bool isWatchFileSystemEnabled() {
    return getBoolValue(watchFileSystemEnabled);
  }
  bool isFileBrowserFolderDoubleClick() const {
    return getBoolValue(fileBrowserFolderDoubleClick);
  }
  int getProjectRoot() { return getIntValue(projectRoot); }
  PathAliasPriority getPathAliasPriority() const {
    return PathAliasPriority(getIntValue(pathAliasPriority));
  }
  bool isLazyLoadRoomsEnabled() { return getBoolValue(lazyLoadRooms); }

  // Interface  tab
  QStringList getStyleSheetList() const;
  const std::vector<std::wstring> &getStyleSheetListW() const {
    return m_styleSheetList;
  }
  void storeOldUnits();
  void resetOldUnits();
  QStringList getLanguageList() const;
  const std::vector<std::wstring> &getLanguageListW() const {
    return m_languageList;
  }
  QMap<int, QString> getRoomMap() const;
  const std::map<int, std::wstring> &getRoomMapW() const { return m_roomMaps; }

  QString getCurrentStyleSheet() const;
  QString getAdditionalStyleSheet() const;
  bool getPixelsOnly() const { return getBoolValue(pixelsOnly); }
  QString getUnits() const;
  QString getCameraUnits() const;
  QString getCurrentRoomChoice() const;
  FunctionEditorToggle getFunctionEditorToggle() {
    return FunctionEditorToggle(getIntValue(functionEditorToggle));
  }
  bool isMoveCurrentEnabled() const {
    return getBoolValue(moveCurrentFrameByClickCellArea);
  }
  bool isActualPixelViewOnSceneEditingModeEnabled() const {
    return getBoolValue(actualPixelViewOnSceneEditingMode);
  }
  bool isSyncSceneAndLevelViewEnabled() const {
    return getBoolValue(syncSceneAndLevelView);
  }
  bool isShowRasterImagesDarkenBlendedInViewerEnabled() const {
    return getBoolValue(showRasterImagesDarkenBlendedInViewer);
  }
  TDimension getIconSize() const { return getSizeValue(iconSize); }
  void getViewValues(int &shrink, int &step) const {
    shrink = getIntValue(viewShrink), step = getIntValue(viewStep);
  }
  int getViewerZoomCenter() const { return getIntValue(viewerZoomCenter); }
  QString getCurrentLanguage() const;
  std::wstring getCurrentLanguageW() const;
  QString getInterfaceFont();
  QString getInterfaceFontStyle();
  bool isColorCalibrationEnabled() const {
    return getBoolValue(colorCalibrationEnabled);
  }
  void setColorCalibrationLutPath(QString monitorName, QString path);
  QString getColorCalibrationLutPath(QString &monitorName) const;
  void setColorCalibrationLutPathW(const std::wstring &monitorName,
                                   const std::wstring &path);
  std::wstring getColorCalibrationLutPathW(
      const std::wstring &monitorName) const;
  bool is30bitDisplayEnabled() const { return getBoolValue(displayIn30bit); }

  bool isViewerIndicatorEnabled() const {
    return getBoolValue(viewerIndicatorEnabled);
  }
  bool isRestoreViewerViewFromLastSessionEnabled() const {
    return getBoolValue(restoreViewerViewFromLastSession);
  }
  bool isRestoreStyleEditorTabEnabled() const {
    return getBoolValue(RestoreStyleEditorTab);
  }

  // Visualization  tab
  bool getShow0ThickLines() const { return getBoolValue(show0ThickLines); }
  bool getRegionAntialias() const { return getBoolValue(regionAntialias); }
  bool getRasterizeAntialias() const {
    return getBoolValue(rasterizeAntialias);
  }

  // Loading  tab
  int getDefaultImportPolicy() { return getIntValue(importPolicy); }
  int getDefaultRenamePolicy() { return getIntValue(renamePolicy); }
  int getDefaultConvertPolicy() { return getIntValue(convertPolicy); }
  bool isAutoExposeEnabled() const { return getBoolValue(autoExposeEnabled); }
  bool isSubsceneFolderEnabled() const {
    return getBoolValue(subsceneFolderEnabled);
  }
  bool isRemoveSceneNumberFromLoadedLevelNameEnabled() const {
    return getBoolValue(removeSceneNumberFromLoadedLevelName);
  }
  bool isIgnoreImageDpiEnabled() const { return getBoolValue(IgnoreImageDpi); }
  int getRasterLevelCachingBehavior() const {
    return getIntValue(rasterLevelCachingBehavior);
  }
  ColumnIconLoadingPolicy getColumnIconLoadingPolicy() const {
    return ColumnIconLoadingPolicy(getIntValue(columnIconLoadingPolicy));
  }

  int addLevelFormat(const LevelFormat &format);  //!< Inserts a new level
                                                  //! format.  \return  The
                                                  //! associated format index.
  void removeLevelFormat(int formatIdx);          //!< Removes a level format.
  const LevelFormat &levelFormat(
      int formatIdx) const;  //!< Retrieves a level format.
  int levelFormatsCount()
      const;  //!< Returns the number of stored level formats.
  /*! \return     Either the index of a matching format, or \p -1 if none
  was found.                                                        */
  int matchLevelFormat(const TFilePath &fp)
      const;  //!< Returns the \a nonnegative index of the first level format
              //!  matching the specified file path, <I>or \p -1 if none</I>.
  bool isAutoRemoveUnusedLevelsEnabled() const {
    return isAutoExposeEnabled() && getBoolValue(autoRemoveUnusedLevels);
  }

  // Saving tab
  TPixel getRasterBackgroundColor() const {
    return getColorValue(rasterBackgroundColor);
  }

  // Import Export Tab
  QString getFfmpegPath() const;
  int getFfmpegTimeout() { return getIntValue(ffmpegTimeout); }
  QString getFastRenderPath() const;
  bool getFfmpegMultiThread() const { return getBoolValue(ffmpegMultiThread); }
  QString getRhubarbPath() const;
  int getRhubarbTimeout() { return getIntValue(rhubarbTimeout); }

  // Drawing  tab
  QString getDefRasterFormat() const;
  // QString getScanLevelType() const { return getStringValue(scanLevelType); }
  int getDefLevelType() const { return getIntValue(DefLevelType); }
  QString getDefAssistantType() const;
  bool isNewLevelSizeToCameraSizeEnabled() const {
    return getBoolValue(newLevelSizeToCameraSizeEnabled);
  }
  double getDefLevelWidth() const { return getDoubleValue(DefLevelWidth); }
  double getDefLevelHeight() const { return getDoubleValue(DefLevelHeight); }
  double getDefLevelDpi() const { return getDoubleValue(DefLevelDpi); }
  bool isAutoCreateEnabled() const { return getBoolValue(EnableAutocreation); }
  int getNumberingSystem() const { return getIntValue(NumberingSystem); }
  bool isAutoStretchEnabled() const { return getBoolValue(EnableAutoStretch); }
  bool isCreationInHoldCellsEnabled() const {
    return getBoolValue(EnableCreationInHoldCells);
  }
  bool isAutorenumberEnabled() const {
    return getBoolValue(EnableAutoRenumber);
  }
  int getVectorSnappingTarget() { return getIntValue(vectorSnappingTarget); }
  bool isSaveUnpaintedInCleanupEnable() const {
    return getBoolValue(saveUnpaintedInCleanup);
  }
  bool isMinimizeSaveboxAfterEditing() const {
    return getBoolValue(minimizeSaveboxAfterEditing);
  }
  bool isUseNumpadForSwitchingStylesEnabled() const {
    return getBoolValue(useNumpadForSwitchingStyles);
  }
  bool getDownArrowLevelStripNewFrame() {
    return getBoolValue(downArrowInLevelStripCreatesNewFrame);
  }
  bool getKeepFillOnVectorSimplify() {
    return getBoolValue(keepFillOnVectorSimplify);
  }
  bool getUseHigherDpiOnVectorSimplify() {
    return getBoolValue(useHigherDpiOnVectorSimplify);
  }

  // Tools Tab
  // bool getDropdownShortcutsCycleOptions() {
  //  return getIntValue(dropdownShortcutsCycleOptions) == 1;
  //}
  bool getFillOnlySavebox() const { return getBoolValue(FillOnlysavebox); }
  bool isMultiLayerStylePickerEnabled() const {
    return getBoolValue(multiLayerStylePickerEnabled);
  }
  QString getCursorBrushType() const;
  QString getCursorBrushStyle() const;
  bool isCursorOutlineEnabled() const {
    return getBoolValue(cursorOutlineEnabled);
  }
  bool isUseStrokeEndCursor() const { return getBoolValue(useStrokeEndCursor); }
  bool isClickTwiceToCreateArcs() {
    return getBoolValue(clickTwiceToCreateArcs);
  }
  int getLevelBasedToolsDisplay() const {
    return getIntValue(levelBasedToolsDisplay);
  }
  bool useCtrlAltToResizeBrushEnabled() const {
    return getBoolValue(useCtrlAltToResizeBrush);
  }
  int getTempToolSwitchTimer() const {
    return getIntValue(tempToolSwitchTimer);
  }
  double getAnimateToolHandleSize() const {
    return getDoubleValue(animateToolHandleSize);
  }
  TPixel32 getAnimateToolColor() const {
    return getColorValue(animateToolColor);
  }
  QString getDefaultStartupTool() const;
  QString getDefaultNewSceneTool() const;

  // Xsheet  tab
  QString getLoadedXsheetLayout() const;
  int getXsheetStep() const {
    return getIntValue(xsheetStep);
  }  //!< Returns the step used for the <I>next/prev step</I> commands.
  bool isXsheetAutopanEnabled() const {
    return getBoolValue(xsheetAutopanEnabled);
  }  //!< Returns whether xsheet pans during playback.
  int isAlwaysDragFrameCell() const {
    return getBoolValue(alwaysDragFrameCell);
  }
  int getDragCellsBehaviour() const { return getIntValue(DragCellsBehaviour); }
  int getDeleteCommandBehaviour() const {
    return getIntValue(deleteCommandBehavior);
  }
  int getPasteCellsBehavior() const { return getIntValue(pasteCellsBehavior); }
  bool isIgnoreAlphaonColumn1Enabled() const {
    return getBoolValue(ignoreAlphaonColumn1Enabled);
  }
  bool isShowKeyframesOnXsheetCellAreaEnabled() const {
    return getBoolValue(showKeyframesOnXsheetCellArea);
  }
  bool isXsheetCameraColumnEnabled() const {
    return getBoolValue(showXsheetCameraColumn);
  }
  bool isUseArrowKeyToShiftCellSelectionEnabled() const {
    return getBoolValue(useArrowKeyToShiftCellSelection);
  }
  bool isInputCellsUsingNumpad() const {
    return getIntValue(cellInputMethod) == 1;
  }
  bool isInputCellsWithoutDoubleClickingEnabled() const {
    return getIntValue(cellInputMethod) == 2;
  }
  bool isShortcutCommandsWhileRenamingCellEnabled() const {
    return getBoolValue(shortcutCommandsWhileRenamingCellEnabled);
  }
  bool isShowXSheetToolbarEnabled() const {
    return getBoolValue(showXSheetToolbar);
  }
  bool isShowXsheetBreadcrumbsEnabled() const {
    return getBoolValue(showXsheetBreadcrumbs);
  }
  bool isExpandFunctionHeaderEnabled() const {
    return getBoolValue(expandFunctionHeader);
  }
  bool isShowColumnNumbersEnabled() const {
    return getBoolValue(showColumnNumbers);
  }
  bool isUnifyColumnVisibilityTogglesEnabled() const {
    return getBoolValue(unifyColumnVisibilityToggles);
  }
  bool isParentColorsInXsheetColumnEnabled() const {
    return getBoolValue(parentColorsInXsheetColumn);
  }
  bool isSyncLevelRenumberWithXsheetEnabled() const {
    return getBoolValue(syncLevelRenumberWithXsheet);
  }
  bool isCurrentTimelineIndicatorEnabled() const {
    return getBoolValue(currentTimelineEnabled);
  }
  void getCurrentColumnData(TPixel &color) const {
    color = getColorValue(currentColumnColor);
  }
  bool isCustomCurrentCellColorEnabled() const {
    return getBoolValue(customCurrentCellColorEnabled);
  }
  void getCurrentCellData(TPixel &color) const {
    color = getColorValue(currentCellColor);
  }
  bool isCustomCurrentColumnOutlineColorEnabled() const {
    return getBoolValue(customCurrentColumnOutlineColorEnabled);
  }
  void getCurrentColumnOutlineColor(TPixel &color) const {
    color = getColorValue(currentColumnOutlineColor);
  }

  LevelNameDisplayType getLevelNameDisplayType() const {
    return LevelNameDisplayType(getIntValue(levelNameDisplayType));
  }
  bool isLevelNameOnEachMarkerEnabled() const {
    return getLevelNameDisplayType() == ShowLevelNameOnEachMarker;
  }
  bool isShowFrameNumberWithLettersEnabled() const {
    return getBoolValue(showFrameNumberWithLetters);
  }
  bool isLinkColumnNameWithLevelEnabled() const {
    return getBoolValue(linkColumnNameWithLevel);
  }

  // Animation  tab
  int getKeyframeType() const { return getIntValue(keyframeType); }
  int getAnimationStep() const { return getIntValue(animationStep); }
  bool isModifyExpressionOnMovingReferencesEnabled() const {
    return getBoolValue(modifyExpressionOnMovingReferences);
  }

  // Preview  tab
  void getBlankValues(int &bCount, TPixel32 &bColor) const {
    bCount = getIntValue(blanksCount), bColor = getColorValue(blankColor);
  }
  bool rewindAfterPlaybackEnabled() const {
    return getBoolValue(rewindAfterPlayback);
  }
  int getShortPlayFrameCount() const {
    return getIntValue(shortPlayFrameCount);
  }
  bool previewAlwaysOpenNewFlipEnabled() const {
    return getBoolValue(previewAlwaysOpenNewFlip);
  }
  bool fitToFlipbookEnabled() const {
    return getBoolValue(fitToFlipbookWhenPreview);
  }
  bool isGeneratedMovieViewEnabled() const {
    return getBoolValue(generatedMovieViewEnabled);
  }

  // Onion Skin  tab
  bool isOnionSkinEnabled() const { return getBoolValue(onionSkinEnabled); }
  int getOnionPaperThickness() const {
    return getIntValue(onionPaperThickness);
  }

  void getOnionData(TPixel &frontColor, TPixel &backColor,
                    bool &inksOnly) const {
    frontColor = getColorValue(frontOnionColor),
    backColor  = getColorValue(backOnionColor),
    inksOnly   = getBoolValue(onionInksOnly);
  }
  bool getOnionSkinDuringPlayback() {
    return getBoolValue(onionSkinDuringPlayback);
  }
  bool areOnionColorsUsedForShiftAndTraceGhosts() const {
    return getBoolValue(useOnionColorsForShiftAndTraceGhosts);
  }
  bool getAnimatedGuidedDrawing() const {
    return getIntValue(animatedGuidedDrawing) == 1;
  }

  // Colors  tab
  TPixel getViewerBgColor() const { return getColorValue(viewerBGColor); }
  TPixel getTableColor() const { return getColorValue(tableColor); }
  TPixel getPreviewBgColor() const { return getColorValue(previewBGColor); }
  TPixel getLevelEditorBoxColor() const {
    return getColorValue(levelEditorBoxColor);
  }
  void getChessboardColors(TPixel32 &col1, TPixel32 &col2) const {
    col1 = getColorValue(chessboardColor1);
    col2 = getColorValue(chessboardColor2);
  }
  void getTranspCheckData(TPixel &bg, TPixel &ink, TPixel &paint) const {
    bg    = getColorValue(transpCheckInkOnBlack);
    ink   = getColorValue(transpCheckInkOnWhite);
    paint = getColorValue(transpCheckPaint);
  }
  // Returns the configured colors used for Ink and Paint check operations
  TPixel getInkCheckColor() const { return getColorValue(inkCheckColor); }
  TPixel getInk1CheckColor() const { return getColorValue(ink1CheckColor); }
  TPixel getPaintCheckColor() const { return getColorValue(paintCheckColor); }

  // Version Control  tab
  bool isSVNEnabled() const { return getBoolValue(SVNEnabled); }
  bool isAutomaticSVNFolderRefreshEnabled() const {
    return getBoolValue(automaticSVNFolderRefreshEnabled);
  }
  bool isLatestVersionCheckEnabled() const {
    return getBoolValue(latestVersionCheckEnabled);
  }

  // Tablet tab
  bool isWinInkEnabled() const { return getBoolValue(winInkEnabled); }
  bool isQtNativeWinInkEnabled() const {
    return getBoolValue(useQtNativeWinInk);
  }

  // Others (not appeared in the popup)
  // Shortcut popup settings
  QString getShortcutPreset();
  // Viewer context menu
  bool isGuidedDrawingEnabled() { return getIntValue(guidedDrawingType) > 0; }
  int getGuidedDrawingType() { return getIntValue(guidedDrawingType); }
  bool getGuidedAutoInbetween() { return getBoolValue(guidedAutoInbetween); }
  int getGuidedInterpolation() { return getIntValue(guidedInterpolationType); }

  void setPrecompute(bool enabled);
  bool getPrecompute() { return m_precompute; }
  bool isAnimationSheetEnabled() const {
    return getIntValue(NumberingSystem) == 1;
  }
  bool isXsheetCameraColumnVisible() const {
    return getBoolValue(showXsheetCameraColumn) &&
           getBoolValue(showKeyframesOnXsheetCellArea);
  }
  int getTextureSize() const { return m_textureSize; }
  std::string getLayerNameEncoding() const { return m_layerNameEncoding; };

  //! What the preferences tell when they change (the signals of a QObject
  //! before step 15d; the interface gets them as Qt signals from
  //! PreferencesSignals, toonzqt). Listeners are called at once, in the
  //! thread that set the value, in the order they were added.
  enum class Event {
    StopAutoSave,
    StartAutoSave,
    AutoSavePeriodChanged,
    FillOnlySaveboxChanged  //!< the value: whether it is now on
  };
  typedef std::function<void(Event event, bool value)> Listener;
  //! Adds a listener; returns its id for removeListener. The rules of
  //! TListenerList (tlistenerlist.h, since step 16e).
  int addListener(Listener listener) {
    return m_listeners.add(std::move(listener));
  }
  void removeListener(int id) { m_listeners.remove(id); }

private:
  void notify(Event event, bool value = false) {
    m_listeners.notify(event, value);
  }
  TListenerList<Event, bool> m_listeners;

private:
  //! An item: its key, type, value (of its type), range, callback.
  struct Item {
    std::string idString;
    PreferencesItemType type;
    PreferencesValue value;
    //! An int or double item read from the file, or given as text through
    //! the Qt view, keeps that text: it is what is written back and what
    //! the Qt view shows (as Preferences kept the QVariant it was given).
    bool hasText = false;
    std::wstring text;
    PreferencesValue min, max;  // int, double, size items
    OnEditedFunc onEditedFunc = nullptr;
  };
  std::map<PreferencesItemId, Item> m_items;

  void initializeOptions();
  void definePreferenceItems();
  void define(PreferencesItemId id, const std::string &idString,
              PreferencesItemType type, const PreferencesValue &defaultValue,
              const PreferencesValue &min = PreferencesValue(0),
              const PreferencesValue &max = PreferencesValue(-1));
  void setCallBack(const PreferencesItemId id, OnEditedFunc func);
  void resolveCompatibility();
  const Item &item(const PreferencesItemId id) const;
  //! The one way values are set: the value (of the item's type), the text
  //! it was given as (or null), whether to write it.
  void setItemValue(const PreferencesItemId id, const PreferencesValue &value,
                    const std::wstring *text, bool saveToFile);
  void writeItem(const Item &item);

  std::unique_ptr<TKeyValueStore> m_settings;

  std::vector<std::wstring> m_languageList, m_styleSheetList;
  std::map<int, std::wstring> m_roomMaps;

  std::vector<LevelFormat> m_levelFormats;

  bool m_precompute = true;
  int m_textureSize = 0;

  std::string m_layerNameEncoding = "SJIS";  // Fixed to SJIS for now. You can

private:
  Preferences();
  ~Preferences();
};

#endif  // PREFERENCES_H
