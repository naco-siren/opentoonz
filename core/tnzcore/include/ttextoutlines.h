#pragma once

#ifndef TTEXTOUTLINES_H
#define TTEXTOUTLINES_H

// The shapes of letters: what the type tool asks of a toolkit (section 6.4 of
// doc/nexttoonz_native_shell_tools.md). TTextService (ttextservice.h) puts
// text into pictures; here it comes as outlines, which become strokes, and as
// one picture per letter, which becomes ink.
//
// The desktop's service is Qt's (tnzqt/ttextoutlines_qt.cpp), the native
// shells' Core Text (tnzapple). There is none until a program sets one: the
// type tool then has no fonts and does nothing.
//
// Lengths are in pixels at 72 dots per inch, which makes them points too; the
// base line is y = 0 and y goes up.

#include "tcommon.h"
#include "tgeometry.h"
#include "traster.h"

#include <memory>
#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TVRENDER_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TTextOutlines {

//! Closed contours, filled together.
struct DVAPI Path {
  enum class Op : char { Move, Line, Cubic };
  struct Element {
    Op op;
    TPointD p;       //!< Where it goes to.
    TPointD c0, c1;  //!< A cubic's two other points.
  };
  std::vector<Element> elements;
  bool winding = false;  //!< Filled by the winding number, else odd-even.

  bool isEmpty() const { return elements.empty(); }
  void moveTo(const TPointD &p) { elements.push_back({Op::Move, p, {}, {}}); }
  void lineTo(const TPointD &p) { elements.push_back({Op::Line, p, {}, {}}); }
  void cubicTo(const TPointD &c0, const TPointD &c1, const TPointD &p) {
    elements.push_back({Op::Cubic, p, c0, c1});
  }

  Path transformed(const TAffine &aff) const;
  //! Whether \p point is inside. Curves are taken as short straight pieces:
  //! not for points that are nearly on the outline.
  bool contains(const TPointD &point) const;
};

struct Metrics {
  int ascent           = 0;
  int descent          = 0;  //!< Below the base line, not negative.
  int height           = 0;
  int lineSpacing      = 0;
  int averageCharWidth = 0;
};

class DVAPI Font {
public:
  virtual ~Font();

  virtual Metrics metrics() const = 0;
  //! From the start of \p character to that of the next one. No kerning.
  virtual int advance(wchar_t character) const = 0;
  //! From the start of the base line.
  virtual Path outline(wchar_t character) const = 0;
  //! 255 where there is nothing, 0 inside. As high as a line (ascent and
  //! descent) and as wide as the letter itself, whose left end is at x = 0.
  virtual TRasterGR8P picture(wchar_t character) const = 0;
};

//! A text with a format of its own (Markdown), laid out as a whole.
struct Document {
  std::wstring source;
  bool markdown           = false;
  bool preserveLineBreaks = true;  //!< Of the source, in Markdown.
  std::wstring family, style;
  int size      = 70;
  bool vertical = false;  //!< Turned by 90 degrees, clockwise.
};
struct Layout {
  std::vector<Path> paths;  //!< One over the other.
  TRectD bounds;            //!< Empty if there are none.
};

class DVAPI Service {
public:
  virtual ~Service();

  virtual std::vector<std::wstring> families() const = 0;
  virtual std::vector<std::wstring> styles(
      const std::wstring &family) const = 0;
  //! Never null: a font that is not there is replaced.
  virtual std::unique_ptr<Font> font(const std::wstring &family,
                                     const std::wstring &style,
                                     int size) const = 0;

  //! False if it cannot do that: by default always.
  virtual bool layOut(const Document &document, Layout &layout) const;
  //! The layout as a picture like a letter's, its bottom left corner at
  //! \p position. Null if there is nothing, or too much.
  virtual TRasterGR8P picture(const Layout &layout, TPoint &position) const;
};

//! The current service; nullptr until a program sets one.
DVAPI Service *service();
//! Sets the service (not owned; it must outlive its use; nullptr: none) and
//! returns the one it replaces.
DVAPI Service *setService(Service *service);

}  // namespace TTextOutlines

#endif
