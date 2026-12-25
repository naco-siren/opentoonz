#pragma once

#ifndef BOARDSETTINGS_H
#define BOARDSETTINGS_H

#include "traster.h"
#include "tfilepath.h"

// TnzCore includes
#include "tstream.h"
#include "ttextservice.h"

#include <memory>
#include <string>
#include <vector>

// The clapperboard: its data in standard types (decision Q18-E), drawn
// through the text service (ttextservice.h, step 18c of
// doc/nexttoonz_core_noqt.md). The settings popup converts to and from Qt's
// types (toonz/boardsettingspopup.cpp).

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class ToonzScene;

class DVAPI BoardItem {
public:
  enum Type {
    FreeText = 0,
    ProjectName,
    SceneName,
    Duration_Frame,
    Duration_SecFrame,
    Duration_HHMMSSFF,
    CurrentDate,
    CurrentDateTime,
    UserName,
    ScenePath_Aliased,
    ScenePath_Full,
    MoviePath_Aliased,
    MoviePath_Full,
    Image,
    TypeCount
  };

  //! how an image item fits its region (Qt::AspectRatioMode's values)
  enum AspectRatioMode {
    IgnoreAspectRatio          = 0,
    KeepAspectRatio            = 1,
    KeepAspectRatioByExpanding = 2
  };

private:
  std::wstring m_name;
  Type m_type;

  // item region, represented by ratio to the whole
  TTextService::Rect m_rect;

  // Basically the font size will be automatically
  // adjusted to fit the item region.
  // The maximum font size can be used to make the font
  // size smaller.
  int m_maximumFontSize;

  // font color
  TPixel32 m_color;

  // font (family, bold, italic; no family: the default font, QFont())
  TTextService::Font m_font;

  std::wstring m_text;
  TFilePath m_imgPath;
  AspectRatioMode m_imgARMode = KeepAspectRatio;

  std::wstring getContentText(const TTextService::Service& service,
                              ToonzScene* scene);

public:
  BoardItem();

  TTextService::Rect getRatioRect() { return m_rect; }
  void setRatioRect(const TTextService::Rect& rect) { m_rect = rect; }

  // returns the item rect in pixels
  TTextService::Rect getItemRect(TDimension imgSize);
  void drawItem(const TTextService::Service& service, TTextService::Painter& p,
                TDimension imgSize, int shrink, ToonzScene* scene);

  std::wstring getName() { return m_name; }
  void setName(const std::wstring& name) { m_name = name; }

  Type getType() { return m_type; }
  void setType(Type type) { m_type = type; }

  int getMaximumFontSize() { return m_maximumFontSize; }
  void setMaximumFontSize(int size) { m_maximumFontSize = size; }

  TPixel32 getColor() { return m_color; }
  void setColor(const TPixel32& color) { m_color = color; }

  //! the font; its pixelSize is not used
  const TTextService::Font& font() { return m_font; }
  void setFontFamily(const std::wstring& family) {
    m_font.family    = family;
    m_font.hasFamily = true;
  }
  void setFontBold(bool on) { m_font.bold = on; }
  void setFontItalic(bool on) { m_font.italic = on; }

  std::wstring getFreeText() { return m_text; }
  void setFreeText(const std::wstring& text) { m_text = text; }

  TFilePath getImgPath() { return m_imgPath; }
  void setImgPath(TFilePath path) { m_imgPath = path; }

  AspectRatioMode getImgARMode() { return m_imgARMode; }
  void setImgARMode(AspectRatioMode mode) { m_imgARMode = mode; }

  void saveData(TOStream& os);
  void loadData(TIStream& is);
};

class DVAPI BoardSettings {
  bool m_active  = false;
  int m_duration = 0;
  std::wstring m_fileNameSuffix;
  // each item where it was made, as in the QList they were in: the popup
  // keeps a pointer to one while others come and go
  std::vector<std::unique_ptr<BoardItem>> m_items;

public:
  BoardSettings();
  BoardSettings(const BoardSettings& other);
  BoardSettings& operator=(const BoardSettings& other);
  ~BoardSettings();

  //! The board, bottom row first; an empty raster without a text service
  //! (TTextService::service()), the caller says so.
  TRaster32P getBoardRaster(TDimension& dim, int shrink, ToonzScene* scene);

  int getDuration() { return m_duration; }

  bool isActive() { return m_active; }
  void setActive(bool on) { m_active = on; }

  int getItemCount() { return int(m_items.size()); }
  BoardItem& getItem(int index) { return *m_items[index]; }

  void setDuration(int f) { m_duration = f; }

  const std::wstring fileNameSuffix() { return m_fileNameSuffix; }
  void setFileNameSuffix(const std::wstring& val) { m_fileNameSuffix = val; }

  void addNewItem(int insertAt = 0);
  void removeItem(int index);
  void swapItems(int, int);

  void saveData(TOStream& os, bool forPreset = false);
  void loadData(TIStream& is);
};

#endif