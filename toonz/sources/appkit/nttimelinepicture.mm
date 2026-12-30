#import "nttimelinepicture.h"

#import <CoreText/CoreText.h>
#import <Foundation/Foundation.h>

#import "ntstrings.h"

#include "toonz/preferences.h"
#include "toonz/txshlevel.h"
#include "toonz/txshleveltypes.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

namespace {

typedef ShellTimelineLayer::Kind Kind;

// How far beside what is drawn a text may begin that is still seen there: its
// block has to be known, however little of it is drawn
int textFrames(const ShellTimelineLayout &layout) {
  return int(std::ceil(288 / layout.frameWidth));
}

//------------------------------------------------------------------------------
// The colours: those of the Qt application's themes Light and Default
// (LevelColumnColor and so on in stuff/config/qss)

struct Color {
  CGFloat r, g, b, a;
};

struct Hsl {
  CGFloat s, l;  // in hundredths
};
struct Tint {
  CGFloat hue;
  struct {
    Hsl fill, border, selected;
  } light, dark;
};
const Tint kVector  = {60, {{40, 77}, {25, 55}, {42, 87}}, {{25, 42}, {25, 27}, {33, 54}}};
const Tint kToonz   = {134, {{40, 71}, {25, 49}, {42, 81}}, {{25, 36}, {25, 21}, {33, 48}}};
const Tint kFull    = {206, {{40, 80}, {25, 58}, {42, 90}}, {{25, 45}, {25, 30}, {33, 57}}};
const Tint kChild   = {285, {{35, 74}, {20, 52}, {37, 84}}, {{20, 39}, {20, 24}, {28, 51}}};
const Tint kFx      = {32, {{38, 72}, {23, 50}, {40, 82}}, {{23, 37}, {23, 22}, {31, 49}}};
const Tint kPalette = {170, {{42, 76}, {27, 54}, {44, 86}}, {{27, 41}, {27, 26}, {35, 53}}};
const Tint kMesh    = {246, {{37, 79}, {22, 57}, {39, 89}}, {{22, 44}, {22, 29}, {30, 56}}};
const Tint kText    = {0, {{0, 92}, {0, 70}, {0, 100}}, {{0, 62}, {0, 40}, {0, 77}}};

const Tint &tintOf(const TXshCell &cell, Kind kind) {
  const TXshLevel *level = cell.m_level.getPointer();
  switch (level ? level->getType() : 0) {
  case PLI_XSHLEVEL:
    return kVector;
  case TZP_XSHLEVEL:
    return kToonz;
  case OVL_XSHLEVEL:
  case TZI_XSHLEVEL:
    return kFull;
  case CHILD_XSHLEVEL:
    return kChild;
  case MESH_XSHLEVEL:
    return kMesh;
  case SND_TXT_XSHLEVEL:
    return kText;
  case SND_XSHLEVEL:
  case PLT_XSHLEVEL:
    return kPalette;
  default:
    return kind == Kind::Fx ? kFx : kFull;
  }
}

Color colorOf(CGFloat hue, const Hsl &c, CGFloat alpha = 1) {
  const CGFloat s = c.s / 100, l = c.l / 100, most = s * std::min(l, 1 - l);
  const auto part = [&](CGFloat n) {
    const CGFloat k = std::fmod(n + hue / 30, 12.);
    return l - most * std::max<CGFloat>(-1, std::min({k - 3, 9 - k, CGFloat(1)}));
  };
  return {part(0), part(8), part(4), alpha};
}

Color ink(const NTTimelineLook &look, CGFloat alpha) {
  const CGFloat v = look.isDark ? 1 : 0;
  return {v, v, v, alpha};
}
Color accent(const NTTimelineLook &look, CGFloat alpha) {
  return {look.accent[0], look.accent[1], look.accent[2], alpha};
}

CGColorRef made(const Color &c) {
  static const CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
  const CGFloat parts[]              = {c.r, c.g, c.b, c.a};
  return CGColorCreate(space, parts);
}
void setFill(CGContextRef context, const Color &c) {
  const CGColorRef color = made(c);
  CGContextSetFillColorWithColor(context, color);
  CGColorRelease(color);
}
void setStroke(CGContextRef context, const Color &c) {
  const CGColorRef color = made(c);
  CGContextSetStrokeColorWithColor(context, color);
  CGColorRelease(color);
}
void fill(CGContextRef context, const Color &c, CGRect rect) {
  setFill(context, c);
  CGContextFillRect(context, rect);
}

//------------------------------------------------------------------------------
// The texts. The same few hundred numbers again and again: they are kept

struct Text {
  id line;  // a CTLine
  CGFloat width = 0;
  // of a line that is all in the font below: what it consists of
  std::vector<CGGlyph> glyphs;
  std::vector<CGFloat> places;
};

CTFontRef font() {
  static const CTFontRef font = CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, 10, nullptr);
  return font;
}

const Text &textOf(const std::wstring &string) {
  static std::unordered_map<std::wstring, Text> texts;
  const auto known = texts.find(string);
  if (known != texts.end()) return known->second;
  if (texts.size() > 4000) texts.clear();
  Text &text         = texts[string];
  NSDictionary *look = @{
    (__bridge NSString *)kCTFontAttributeName : (__bridge id)font(),
    (__bridge NSString *)kCTForegroundColorFromContextAttributeName : @YES
  };
  const CTLineRef line = CTLineCreateWithAttributedString(
      (__bridge CFAttributedStringRef)[[NSAttributedString alloc] initWithString:toNSString(string)
                                                                      attributes:look]);
  text.line             = CFBridgingRelease(line);
  text.width            = CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
  const CFArrayRef runs = CTLineGetGlyphRuns(line);
  if (CFArrayGetCount(runs) != 1) return text;
  const CTRunRef run = (CTRunRef)CFArrayGetValueAtIndex(runs, 0);
  const auto its = (CTFontRef)CFDictionaryGetValue(CTRunGetAttributes(run), kCTFontAttributeName);
  if (!its || !CFEqual(its, font())) return text;  // (another alphabet)
  std::vector<CGPoint> places(CTRunGetGlyphCount(run));
  text.glyphs.resize(places.size());
  CTRunGetGlyphs(run, CFRangeMake(0, 0), text.glyphs.data());
  CTRunGetPositions(run, CFRangeMake(0, 0), places.data());
  for (const CGPoint &p : places) text.places.push_back(p.x);
  return text;
}
CGFloat widthOf(const std::wstring &text) { return textOf(text).width; }
void draw(CGContextRef context, const std::wstring &text, const Color &color, CGFloat x,
          CGFloat baseline, CGFloat narrower = 1) {
  setFill(context, color);
  CGContextSaveGState(context);
  CGContextTranslateCTM(context, x, baseline);
  // (not the text's own matrix: that has the letters narrower, not their places)
  CGContextScaleCTM(context, narrower, -1);
  CGContextSetTextMatrix(context, CGAffineTransformIdentity);
  CGContextSetTextPosition(context, 0, 0);
  CTLineDraw((__bridge CTLineRef)textOf(text).line, context);
  CGContextRestoreGState(context);
}

// What is drawn in one colour, all at once: of a layer with another drawing in
// every frame that takes a fraction of the time
struct Rects {
  std::vector<CGRect> rects;
  void drawIn(CGContextRef context, const Color &color) {
    if (rects.empty()) return;
    setFill(context, color);
    CGContextFillRects(context, rects.data(), rects.size());
    rects.clear();
  }
};
struct Tints {
  Rects fill, selected, border, grip;
};
struct Glyphs {
  std::vector<CGGlyph> glyphs;
  std::vector<CGPoint> places;
  bool add(const Text &text, CGFloat x, CGFloat baseline) {
    if (text.glyphs.empty()) return false;
    glyphs.insert(glyphs.end(), text.glyphs.begin(), text.glyphs.end());
    for (CGFloat place : text.places) places.push_back(CGPointMake(x + place, -baseline));
    return true;
  }
  void drawIn(CGContextRef context, const Color &color) {
    if (glyphs.empty()) return;
    setFill(context, color);
    CGContextSetTextMatrix(context, CGAffineTransformMakeScale(1, -1));
    CTFontDrawGlyphs(font(), glyphs.data(), places.data(), glyphs.size(), context);
    glyphs.clear(), places.clear();
  }
};

//------------------------------------------------------------------------------

struct Cells {
  CGContextRef context;
  const ShellTimeline &timeline;
  const ShellTimelineLayout &layout;
  const NTTimelineLook &look;
  int from, to;  // the frames that are drawn
  ShellCells selected;

  void drawSpans(const std::vector<ShellTimelineSpan> &spans, const ShellTimelineLayer &layer,
                 int column) const {
    const CGFloat alpha = layer.isVisible ? 1 : 0.4;
    std::map<const Tint *, Tints> tints;
    std::vector<CGRect> places;
    for (const ShellTimelineSpan &span : spans) {
      Tints &tint     = tints[&tintOf(span.cell, layer.kind)];
      const CGFloat y = layout.y(column), height = layout.layerHeight;
      const CGFloat left = layout.x(span.from), right = layout.x(span.to + 1);
      const CGRect all =
          CGRectMake(left, y + 1, right - left - (span.isGoingOn ? 0 : 1), height - 2);
      places.push_back(all);
      tint.fill.rects.push_back(all);
      if (!layer.isForeign())
        tint.grip.rects.push_back(
            CGRectMake(left, all.origin.y, all.size.width, layout.gripHeight - 1));
      if (selected.c0 <= column && column <= selected.c1) {
        const int r0 = std::max(selected.r0, span.from), r1 = std::min(selected.r1, span.to);
        if (r0 <= r1)
          tint.selected.rects.push_back(CGRectIntersection(
              all, CGRectMake(layout.x(r0), y, layout.x(r1 + 1) - layout.x(r0), height)));
      }
      if (!span.isBegun)
        tint.border.rects.push_back(CGRectMake(left, all.origin.y, 1.5, all.size.height));
    }
    for (auto &one : tints) {
      const Tint &tint   = *one.first;
      const auto &colors = look.isDark ? tint.dark : tint.light;
      const Color border = colorOf(tint.hue, colors.border, alpha);
      if (layer.isForeign()) {
        const std::vector<CGRect> all = one.second.fill.rects;
        one.second.fill.drawIn(context, colorOf(tint.hue, colors.fill, alpha));
        one.second.selected.drawIn(context, colorOf(tint.hue, colors.selected, alpha));
        for (const CGRect &rect : all) hatch(rect, border);
      }
      one.second.fill.drawIn(context, colorOf(tint.hue, colors.fill, alpha));
      one.second.selected.drawIn(context, colorOf(tint.hue, colors.selected, alpha));
      one.second.grip.drawIn(context, colorOf(tint.hue, colors.border, 0.35 * alpha));
      one.second.border.drawIn(context, border);
    }
    Glyphs glyphs;
    for (size_t i = 0; i < spans.size(); ++i) drawText(spans[i], layer, places[i], alpha, glyphs);
    glyphs.drawIn(context, ink(look, 0.85 * alpha));
  }

  // Not to be worked on here
  void hatch(CGRect rect, const Color &color) const {
    const CGFloat step = 7, height = rect.size.height;
    CGContextSaveGState(context);
    CGContextClipToRect(context, rect);
    setStroke(context, {color.r, color.g, color.b, 0.5 * color.a});
    CGContextSetLineWidth(context, 1);
    // (from places that do not depend on what is drawn)
    for (CGFloat x = step * std::floor((CGRectGetMinX(rect) - height) / step);
         x < CGRectGetMaxX(rect); x += step) {
      CGContextMoveToPoint(context, x, CGRectGetMaxY(rect));
      CGContextAddLineToPoint(context, x + height, CGRectGetMinY(rect));
    }
    CGContextStrokePath(context);
    CGContextRestoreGState(context);
  }

  // Which drawing it is, at its start; and of which level, if there is room
  void drawText(const ShellTimelineSpan &span, const ShellTimelineLayer &layer, CGRect rect,
                CGFloat alpha, Glyphs &glyphs) const {
    if (span.isBegun) return;
    const TXshLevel *level = span.cell.m_level.getPointer();
    const CGFloat room =
        std::min<CGFloat>(rect.size.width, textFrames(layout) * layout.frameWidth) - 4;
    if (room <= 4) return;  // not for a single digit
    std::wstring text;
    if (layer.kind == Kind::Fx || layer.kind == Kind::Sound)
      text = layer.name;
    else {
      text = ::to_wstring(span.cell.m_frameId.expand(TFrameId::NO_PAD));
      if (level && layer.kind == Kind::Palette)
        text = level->getName();
      else if (level && span.isFirstOfLevel) {
        const std::wstring both = level->getName() + L" " + text;
        if (widthOf(both) <= room) text = both;
      }
    }
    const CGFloat width = widthOf(text);
    const CGFloat y     = rect.origin.y + 0.5 * rect.size.height + (layer.isForeign() ? 3.5 : 6);
    if (width <= 0) return;
    if (width <= room && glyphs.add(textOf(text), rect.origin.x + 3, y)) return;
    const CGFloat narrower = std::min<CGFloat>(1, room / width);
    if (narrower >= 0.7)
      return draw(context, text, ink(look, 0.85 * alpha), rect.origin.x + 3, y, narrower);
    if (!layer.isForeign()) return;  // (half a number is another one)
    CGContextSaveGState(context);
    CGContextClipToRect(context,
                        CGRectMake(rect.origin.x, rect.origin.y, room + 3, rect.size.height));
    draw(context, text, ink(look, 0.85 * alpha), rect.origin.x + 3, y);
    CGContextRestoreGState(context);
  }

  void drawKeyframes(int column) const {
    const CGFloat y = layout.y(column) + layout.layerHeight - 4, half = 2.5;
    for (int row : timeline.keyframes(column, from, to)) {
      const CGFloat x = layout.x(row) + 0.5 * layout.frameWidth;
      CGContextMoveToPoint(context, x - half, y);
      CGContextAddLineToPoint(context, x, y - half);
      CGContextAddLineToPoint(context, x + half, y);
      CGContextAddLineToPoint(context, x, y + half);
      CGContextClosePath(context);
      setFill(context, look.isDark ? Color{1, 0.75, 0.3, 1} : Color{0.75, 0.35, 0, 1});
      CGContextFillPath(context);
    }
  }
};

}  // namespace

//------------------------------------------------------------------------------

void ntDrawTimelineCells(CGContextRef context, CGRect dirty, const ShellTimeline &timeline,
                         const ShellTimelineLayout &layout, const NTTimelineLook &look,
                         const ShellTimelineLayout::LayerOf &layerOf) {
  dirty = CGRectIntersection(dirty, CGRectMake(0, 0, layout.width(), layout.height()));
  if (CGRectIsEmpty(dirty)) return;
  const int from  = std::max(0, layout.rowAt(CGRectGetMinX(dirty))),
            to    = std::min(layout.frames - 1, layout.rowAt(CGRectGetMaxX(dirty))),
            above = std::min(layout.layers - 1, layout.columnAt(CGRectGetMinY(dirty))),
            below = std::max(0, layout.columnAt(CGRectGetMaxY(dirty)));
  Cells cells{context, timeline, layout, look, from, to, timeline.selection()};
  CGContextSaveGState(context);
  CGContextClipToRect(context, dirty);

  // where nothing is: past the end of the scene it is darker
  const Color ground = look.isDark ? Color{0.13, 0.13, 0.13, 1} : Color{0.97, 0.97, 0.97, 1};
  fill(context, ground, dirty);
  const CGFloat end = layout.x(timeline.rowCount());
  if (end < CGRectGetMaxX(dirty))
    fill(context, {0, 0, 0, look.isDark ? 0.3 : 0.07},
         CGRectIntersection(dirty, CGRectMake(end, 0, layout.width() - end, layout.height())));
  Rects grid;
  const int every = layout.frameWidth < 8 ? 5 : 1;
  for (int row = from - from % every; row <= to + 1; row += every)
    grid.rects.push_back(CGRectMake(layout.x(row) - 1, dirty.origin.y, 1, dirty.size.height));
  for (int column = below; column <= above; ++column)
    grid.rects.push_back(
        CGRectMake(dirty.origin.x, layout.y(column) + layout.layerHeight - 1, dirty.size.width, 1));
  grid.drawIn(context, ink(look, 0.07));

  const int beside = textFrames(layout);
  for (int column = below; column <= above; ++column) {
    const ShellTimelineLayer layer = layerOf(column);
    // (what begins or ends beyond is to be known as far as its text goes)
    std::vector<ShellTimelineSpan> spans =
        timeline.spans(column, std::max(0, from - beside), to + beside);
    spans.erase(std::remove_if(spans.begin(), spans.end(),
                               [&](const ShellTimelineSpan &span) {
                                 return span.to < from || span.from > to;
                               }),
                spans.end());
    cells.drawSpans(spans, layer, column);
    cells.drawKeyframes(column);
  }

  if (!cells.selected.isEmpty()) {
    const ShellCells &s = cells.selected;
    const CGRect rect =
        CGRectMake(layout.x(s.r0), layout.y(s.c1), layout.x(s.r1 + 1) - layout.x(s.r0),
                   (s.c1 - s.c0 + 1) * layout.layerHeight);
    fill(context, accent(look, 0.12), rect);
    setStroke(context, accent(look, 1));
    CGContextStrokeRectWithWidth(context, CGRectInset(rect, 0.5, 0.5), 1);
    const auto tab = [&](const ShellTimelineLayout::Rect &r) {
      const CGRect all   = CGRectInset(CGRectMake(r.x, r.y, r.width, r.height), 0.5, 0.5);
      const CGPathRef on = CGPathCreateWithRoundedRect(all, 2.5, 2.5, nullptr);
      CGContextAddPath(context, on);
      setFill(context, accent(look, 1));
      CGContextFillPath(context);
      CGPathRelease(on);
      fill(context, {1, 1, 1, 0.9},
           CGRectMake(CGRectGetMidX(all) - 0.5, all.origin.y + 3, 1, all.size.height - 6));
    };
    if (ShellTimelineLayout::hasEnd(timeline, layerOf)) tab(layout.end(s));
    if (look.isCommandDown && ShellTimelineLayout::hasStart(timeline, layerOf))
      tab(layout.start(s));
  }

  // where a block that is dragged is to go, red if it cannot
  ShellCells aim;
  bool isThere;
  if (timeline.aim(aim, isThere)) {
    const CGRect rect =
        CGRectMake(layout.x(aim.r0), layout.y(aim.c1), layout.x(aim.r1 + 1) - layout.x(aim.r0),
                   (aim.c1 - aim.c0 + 1) * layout.layerHeight);
    setStroke(context, isThere ? accent(look, 1) : Color{1, 0.23, 0.19, 1});
    CGContextStrokeRectWithWidth(context, CGRectInset(rect, 1, 1), 2);
  }
  CGContextRestoreGState(context);
}

namespace {

// RowArea::drawOnionSkinSelection(): the colours are those of the drawings that
// shine through. A mark whose opacity somebody chose is darker.
void drawMarks(CGContextRef context, CGRect bounds, CGFloat left, const ShellTimeline &timeline,
               const ShellTimelineLayout &layout, const NTTimelineLook &look,
               const NTOnionLook &onion) {
  TPixel32 front, back;
  bool isInkOnly;
  Preferences::instance()->getOnionData(front, back, isInkOnly);
  const auto colorOf = [](const TPixel32 &p, CGFloat by) {
    return Color{by * p.r / 255, by * p.g / 255, by * p.b / 255, 1};
  };
  const Color fixed = look.isDark ? Color{0, 0.85, 0.85, 1} : Color{0, 0.6, 0.93, 1};
  const auto dark   = [](Color c) { return Color{0.5 * c.r, 0.5 * c.g, 0.5 * c.b, c.a}; };
  const auto edge   = [&](const Color &c) { return look.isDark ? c : dark(c); };
  const int current = timeline.currentRow();
  const auto x      = [&](int row) {
    return bounds.origin.x + layout.x(row) - left + 0.5 * layout.frameWidth;
  };
  const CGFloat above = 0.25 * layout.markHeight, below = 0.72 * layout.markHeight;

  fill(context, ink(look, 0.06), bounds);
  // from the first to the last of those that go with the current frame
  int first = current, last = current;
  for (const ShellOnionMark &mark : onion.marks)
    if (!mark.isFixed) first = std::min(first, mark.row), last = std::max(last, mark.row);
  const auto line = [&](int from, int to, const Color &color) {
    if (from == to) return;
    const CGFloat dashes[] = {3, 2};
    CGContextSetLineDash(context, 0, dashes, onion.isOn ? 0 : 2);
    setStroke(context, onion.isOn ? color : ink(look, 0.45));
    CGContextMoveToPoint(context, x(from), below);
    CGContextAddLineToPoint(context, x(to), below);
    CGContextStrokePath(context);
    CGContextSetLineDash(context, 0, nullptr, 0);
  };
  CGContextSetLineWidth(context, 1);
  line(first, current, edge(colorOf(back, 1)));
  line(current, last, edge(colorOf(front, 1)));

  const CGFloat radius = std::min(3.5, std::max(2., 0.5 * layout.frameWidth - 0.5));
  const auto dot       = [&](CGFloat cx, CGFloat cy, const Color *inside, const Color &around) {
    const CGRect rect = CGRectMake(cx - radius, cy - radius, 2 * radius, 2 * radius);
    if (inside) {
      setFill(context, *inside);
      CGContextFillEllipseInRect(context, rect);
    }
    setStroke(context, around);
    CGContextStrokeEllipseInRect(context, CGRectInset(rect, 0.5, 0.5));
  };
  for (const ShellOnionMark &mark : onion.marks) {
    // (the drawing of the current frame does not shine through itself)
    if (mark.row == current || x(mark.row) < bounds.origin.x - layout.frameWidth ||
        x(mark.row) > CGRectGetMaxX(bounds) + layout.frameWidth)
      continue;
    const Color color  = mark.isFixed ? fixed : colorOf(mark.row < current ? back : front, 1);
    const Color inside = mark.isAutomatic ? color : dark(color);
    dot(x(mark.row), mark.isFixed ? above : below, onion.isOn ? &inside : nullptr, edge(color));
  }

  // the current frame: what is before it and what comes after
  for (bool isFront : {false, true}) {
    const Color color = colorOf(isFront ? front : back, 1);
    CGContextAddArc(context, x(current), below, 5, 0.5 * M_PI, 1.5 * M_PI, isFront);
    CGContextClosePath(context);
    setFill(context, {color.r, color.g, color.b, onion.isOn ? 0.6 : 0.2});
    setStroke(context, edge(color));
    CGContextDrawPath(context, kCGPathFillStroke);
  }

  if (onion.pointed >= 0 && onion.pointed != current)
    dot(x(onion.pointed), onion.isPointedFixed ? above : below, nullptr, accent(look, 1));
}

}  // namespace

void ntDrawTimelineRuler(CGContextRef context, CGRect bounds, CGFloat left,
                         const ShellTimeline &timeline, const ShellTimelineLayout &layout,
                         const NTTimelineLook &look, const NTOnionLook &onion,
                         const ShellPlayback::Range &range) {
  if (layout.markHeight > 0) {
    CGRect marks      = bounds;
    marks.size.height = layout.markHeight;
    CGContextSaveGState(context);
    CGContextClipToRect(context, marks);
    drawMarks(context, marks, left, timeline, layout, look, onion);
    CGContextRestoreGState(context);
  }
  CGContextSaveGState(context);
  CGContextTranslateCTM(context, 0, layout.markHeight);
  bounds.size.height -= layout.markHeight;
  const CGFloat height = bounds.size.height, baseline = height - 6;
  const auto x = [&](int row) { return bounds.origin.x + layout.x(row) - left; };
  // (one number is as wide as two frames, or more of narrow ones)
  const int every = layout.numbersEvery();
  const int from  = std::max(0, layout.rowAt(left - 36)),
            to    = layout.rowAt(left + bounds.size.width);
  CGContextSaveGState(context);
  CGContextClipToRect(context, bounds);
  const int count = timeline.rowCount();
  if (x(count) < CGRectGetMaxX(bounds))
    fill(context, {0, 0, 0, look.isDark ? 0.3 : 0.07},
         CGRectMake(std::max(bounds.origin.x, x(count)), 0, bounds.size.width, height));
  // what is played, if that is not all of it
  if (!range.isEmpty())
    fill(context, accent(look, 0.2),
         CGRectMake(x(range.from), 0, x(range.to + 1) - x(range.from), height));
  for (int row = from; row <= to; ++row) {
    const bool isNumbered = row == 0 || (row + 1) % every == 0;
    if (!isNumbered && layout.frameWidth < 8 && (row + 1) % 5) continue;
    fill(context, ink(look, isNumbered ? 0.35 : 0.15),
         CGRectMake(x(row) - 1, isNumbered ? 4 : height - 5, 1, height));
    if (isNumbered)
      draw(context, std::to_wstring(row + 1), ink(look, row < count ? 0.75 : 0.4), x(row) + 3,
           baseline);
  }
  fill(context, ink(look, 0.15), CGRectMake(bounds.origin.x, height - 1, bounds.size.width, 1));

  const int current         = timeline.currentRow();
  const std::wstring number = std::to_wstring(current + 1);
  const CGFloat width = widthOf(number), room = std::max<CGFloat>(layout.frameWidth, width + 6);
  fill(context, accent(look, 1), CGRectMake(x(current), 2, room, height - 2));
  draw(context, number, {1, 1, 1, 1}, x(current) + 0.5 * (room - width), baseline);
  CGContextRestoreGState(context);
  if (!range.isEmpty()) {
    const auto end = [&](CGFloat at, CGFloat inwards) {
      CGContextMoveToPoint(context, at, 0);
      CGContextAddLineToPoint(context, at + inwards, 0);
      CGContextAddLineToPoint(context, at, layout.rangeHeight);
      CGContextClosePath(context);
      setFill(context, look.isDark ? Color{1, 1, 1, 1} : Color{0.1, 0.1, 0.1, 1});
      setStroke(context, look.isDark ? Color{0, 0, 0, 1} : Color{1, 1, 1, 1});
      CGContextSetLineWidth(context, 1);
      CGContextDrawPath(context, kCGPathFillStroke);
    };
    end(x(range.from), 8);
    end(x(range.to + 1), -8);
  }
  CGContextRestoreGState(context);
}
