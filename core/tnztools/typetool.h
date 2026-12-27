#pragma once

#ifndef TYPETOOL_H
#define TYPETOOL_H

// The type tool. The letters come from TTextOutlines (ttextoutlines.h), what
// it remembers from typetooltext.h; the window of its text history is the
// interface's, asked for with TToolServices::makeTypeToolWindow().

#include "tools/tool.h"
#include "typetooltext.h"

#include "tproperty.h"
#include "ttextoutlines.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"

#include <memory>
#include <string>
#include <utility>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TUndo;

//! The window of the type tool's text history, where a text and its font are
//! edited too. It uses the tool's public functions.
class TypeToolWindow {
public:
  virtual ~TypeToolWindow() {}
  //! Opens it, or brings it to the front.
  virtual void show() = 0;
  virtual void hide() = 0;
  //! Whether it has been opened, hidden or not. If so it is told of what
  //! happens on the canvas, and keeps the history's draft up to date.
  virtual bool isThere() const = 0;

  virtual void setText(const std::wstring &text) = 0;
  virtual void fontChanged()                     = 0;
  virtual void entriesChanged()                  = 0;
};

//-----------------------------------------------------------------------------

class DVAPI TypeTool final : public TTool {
public:
  typedef TypeToolText::TypeToolFontSettings FontSettings;

  TypeTool();
  ~TypeTool();

  // for the window

  TypeToolText::TypeToolTextHistory &textHistory() { return m_textHistory; }
  //! The history's draft was changed: writes \p text on the canvas, if there
  //! is a place for it.
  void setTextFromHistory(const std::wstring &text);
  FontSettings currentFontSettings() const;
  void applyFontSettings(const FontSettings &font);
  const TEnumProperty::Range &fontFamilies() const;
  const TEnumProperty::Range &fontStyles() const;
  const TEnumProperty::Range &fontSizes() const;
  bool verticalOrientation() const { return m_isVertical; }

  // TTool

  ToolType getToolType() const override { return TTool::LevelWriteTool; }
  void updateTranslation() override;
  TPropertyGroup *getProperties(int targetType) override {
    return &m_prop[targetType];
  }
  bool onPropertyChanged(std::string propertyName) override;
  int getCursorId() const override;

  void draw(TToolPainter &painter) override;
  void mouseMove(const TPointD &pos, const TMouseEvent &) override;
  bool preLeftButtonDown() override;
  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override;
  void rightButtonDown(const TPointD &pos, const TMouseEvent &) override;
  bool keyDown(const TKeyEvent &event) override;
  void onInputText(const std::wstring &preedit, const std::wstring &commit,
                   int replacementStart, int replacementLen) override;

  void reset() override;
  void onActivate() override;
  void onDeactivate() override;
  void onImageChanged() override;

private:
  //! A character of the text, or the end of a line.
  struct Letter {
    TImageP image;  //!< The kind of the level's; null: the end of a line.
    double advance = 0;
    TPointD position;
    wchar_t key;
    int styleId = 0;

    bool isReturn() const { return key == L'\r'; }
  };

  void init();
  void loadFonts();
  void initTypeFaces();
  void setFont(const std::wstring &family);
  void setTypeface(const std::wstring &typeface);
  void setSize(const std::wstring &size);
  void setVertical(bool vertical);
  void makeFont();

  void setImage(Letter &letter, bool vector) const;
  double advanceOf(const Letter &letter) const;
  void updateLetters();
  void updateCharPositions(int updateFrom = 0);
  void updateCursorPoint();
  void updateTextBox();
  void updateMouseCursor(const TPointD &pos);
  void setCursorIndexFromPoint(const TPointD &point);

  void replaceText(const std::wstring &text, int from, int to);
  void addReturn();
  void deleteKey();
  std::wstring currentText() const;
  void stopEditing();

  void addTextToImage();
  void addTextToVectorImage(const TVectorImageP &currentImage,
                            std::vector<const TVectorImage *> &images);
  void addTextToToonzImage(const TToonzImageP &currentImage);

  bool isFormattedText() const;
  bool updateFormattedText();
  void drawFormattedText(TToolPainter &painter);
  void addFormattedTextToToonzImage(const TToonzImageP &image);

  bool hasWindow() const { return m_window && m_window->isThere(); }
  void showWindow();
  void textHistoryEntryChanged();
  void syncTextHistoryDraft();
  void syncTextHistoryFontSettings();

  // Properties
  TEnumProperty m_fontFamilyMenu;
  TEnumProperty m_typeFaceMenu;
  TBoolProperty m_vertical;
  TBoolProperty m_textHistoryEnabled;
  TEnumProperty m_size;
  TPropertyGroup m_prop[2];

  // The font in use: the menus' values once they have been checked, the size
  // in the level's units.
  std::wstring m_fontFamily;
  std::wstring m_typeface;
  double m_dimension;
  std::unique_ptr<TTextOutlines::Font> m_font;
  TTextOutlines::Metrics m_metrics;

  bool m_validFonts;  // false iff there are problems with font loading
  bool m_initialized;

  int m_cursorId;
  double m_pixelSize;

  std::vector<Letter> m_string;
  int m_cursorIndex;  // of the letter after the cursor
  // Where the text being composed by the input method is in m_string: from
  // first to second - 1.
  std::pair<int, int> m_preeditRange;
  TRectD m_textBox;
  TPointD m_cursorPoint;  // the cursor's upper end
  TPointD m_startPoint;   // where the first letter stands: the click
  bool m_isVertical;

  TUndo *m_undo;

  TypeToolText::TypeToolTextHistory m_textHistory;
  std::unique_ptr<TypeToolWindow> m_window;

  // A text with a format of its own (Markdown), as last laid out
  TypeToolText::TypeToolTextEntry m_formattedEntry;
  TTextOutlines::Layout m_formattedLayout;
  TVectorImageP m_formattedVector;
  TToonzImageP m_formattedRaster;
  TPointD m_formattedRasterOffset;
  bool m_formattedCacheValid = false;
  bool m_formattedVertical   = false;
  bool m_formattedIsVector   = false;
  int m_formattedStyle       = -1;
  std::wstring m_formattedError;
};

#endif
