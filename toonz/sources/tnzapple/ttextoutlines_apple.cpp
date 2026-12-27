#include "ttextoutlines_apple.h"

#include "corefoundation.h"

#include "ttextoutlines.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>

using namespace TTextOutlines;
using namespace TnzApple;

namespace {

Ref<CTFontDescriptorRef> descriptorOf(const std::wstring &family,
                                      const std::wstring &style) {
  const Ref<CFStringRef> familyName = string(family), styleName = string(style);
  const void *keys[] = {kCTFontFamilyNameAttribute, kCTFontStyleNameAttribute};
  const void *values[] = {(CFStringRef)familyName, (CFStringRef)styleName};
  const Ref<CFDictionaryRef> attributes(CFDictionaryCreate(
      nullptr, keys, values, style.empty() ? 1 : 2,
      &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks));
  return Ref<CTFontDescriptorRef>(
      CTFontDescriptorCreateWithAttributes(attributes));
}

//-----------------------------------------------------------------------------

struct Outlining {
  Path path;
  CGPoint at = CGPointZero;
};

void addElement(void *info, const CGPathElement *element) {
  Outlining &o     = *static_cast<Outlining *>(info);
  const CGPoint *p = element->points;
  const auto point = [](const CGPoint &q) { return TPointD(q.x, q.y); };
  switch (element->type) {
  case kCGPathElementMoveToPoint:
    o.path.moveTo(point(p[0]));
    o.at = p[0];
    break;
  case kCGPathElementAddLineToPoint:
    o.path.lineTo(point(p[0]));
    o.at = p[0];
    break;
  case kCGPathElementAddQuadCurveToPoint: {
    const TPointD from = point(o.at), by = point(p[0]), to = point(p[1]);
    o.path.cubicTo(from + (2.0 / 3) * (by - from), to + (2.0 / 3) * (by - to),
                   to);
    o.at = p[1];
    break;
  }
  case kCGPathElementAddCurveToPoint:
    o.path.cubicTo(point(p[0]), point(p[1]), point(p[2]));
    o.at = p[2];
    break;
  case kCGPathElementCloseSubpath:  // contours are closed anyway
    break;
  }
}

//-----------------------------------------------------------------------------

class AppleFont final : public Font {
  Ref<CTFontRef> m_font;

  struct Glyph {
    Ref<CTFontRef> font;
    CGGlyph glyph;
  };

  // In another font if this one does not have the character.
  Glyph glyphOf(wchar_t character) const {
    const Ref<CFStringRef> text = string(std::wstring(1, character));
    UniChar units[2]            = {};
    const CFIndex count         = std::min<CFIndex>(2, CFStringGetLength(text));
    CFStringGetCharacters(text, CFRangeMake(0, count), units);
    CGGlyph glyphs[2] = {};
    if (CTFontGetGlyphsForCharacters(m_font, units, glyphs, count))
      return {m_font, glyphs[0]};
    const Ref<CTFontRef> other(
        CTFontCreateForString(m_font, text, CFRangeMake(0, count)));
    if (other && CTFontGetGlyphsForCharacters(other, units, glyphs, count))
      return {other, glyphs[0]};
    return {m_font, 0};
  }

  static Ref<CGPathRef> pathOf(const Glyph &g) {
    return Ref<CGPathRef>(CTFontCreatePathForGlyph(g.font, g.glyph, nullptr));
  }

  int averageCharWidth() const {
    // xAvgCharWidth of the OS/2 table
    const Ref<CFDataRef> table(
        CTFontCopyTable(m_font, kCTFontTableOS2, kCTFontTableOptionNoOptions));
    if (table && CFDataGetLength(table) >= 4) {
      const UInt8 *bytes = CFDataGetBytePtr(table);
      const int units    = SInt16(bytes[2] << 8 | bytes[3]);
      if (units > 0)
        return (int)std::lround(units * CTFontGetSize(m_font) /
                                CTFontGetUnitsPerEm(m_font));
    }
    return advance(L'x');
  }

public:
  explicit AppleFont(const Ref<CTFontRef> &font) : m_font(font) {}

  Metrics metrics() const override {
    Metrics m;
    m.ascent           = (int)std::lround(CTFontGetAscent(m_font));
    m.descent          = (int)std::lround(CTFontGetDescent(m_font));
    m.height           = m.ascent + m.descent;
    m.lineSpacing      = m.height + (int)std::lround(CTFontGetLeading(m_font));
    m.averageCharWidth = averageCharWidth();
    return m;
  }

  int advance(wchar_t character) const override {
    const Glyph g = glyphOf(character);
    return (int)std::lround(CTFontGetAdvancesForGlyphs(
        g.font, kCTFontOrientationHorizontal, &g.glyph, nullptr, 1));
  }

  Path outline(wchar_t character) const override {
    Outlining o;
    o.path.winding = true;
    if (const Ref<CGPathRef> path = pathOf(glyphOf(character)))
      CGPathApply(path, &o, addElement);
    return o.path;
  }

  TRasterGR8P picture(wchar_t character) const override {
    const Metrics m           = metrics();
    const Ref<CGPathRef> path = pathOf(glyphOf(character));
    const CGRect box  = path ? CGPathGetPathBoundingBox(path) : CGRectNull;
    const bool empty  = CGRectIsEmpty(box);
    const double left = empty ? 0 : std::floor(CGRectGetMinX(box));
    const int width =
        empty ? advance(character) : int(std::ceil(CGRectGetMaxX(box)) - left);
    if (width <= 0 || m.height <= 0) return TRasterGR8P();
    TRasterGR8P picture(width, m.height);
    picture->fill(TPixelGR8(255));
    if (empty) return picture;

    // The context's first row is the top one, the raster's the bottom one.
    const Ref<CGColorSpaceRef> gray(CGColorSpaceCreateDeviceGray());
    const Ref<CGContextRef> context(
        CGBitmapContextCreate(picture->getRawData(), width, m.height, 8,
                              picture->getWrap(), gray, kCGImageAlphaNone));
    CGContextTranslateCTM(context, -left, m.height - m.descent);
    CGContextScaleCTM(context, 1, -1);
    CGContextSetGrayFillColor(context, 0, 1);
    CGContextAddPath(context, path);
    CGContextFillPath(context);
    return picture;
  }
};

//-----------------------------------------------------------------------------

class AppleOutlines final : public Service {
public:
  std::vector<std::wstring> families() const override {
    std::vector<std::wstring> out;
    const Ref<CFArrayRef> names(CTFontManagerCopyAvailableFontFamilyNames());
    for (CFIndex i = 0; names && i < CFArrayGetCount(names); ++i) {
      const std::wstring name =
          wideString((CFStringRef)CFArrayGetValueAtIndex(names, i));
      if (!name.empty() && name[0] != L'.') out.push_back(name);  // private
    }
    std::sort(out.begin(), out.end());
    return out;
  }

  std::vector<std::wstring> styles(const std::wstring &family) const override {
    std::vector<std::wstring> out;
    const Ref<CFArrayRef> fonts(CTFontDescriptorCreateMatchingFontDescriptors(
        descriptorOf(family, std::wstring()), nullptr));
    for (CFIndex i = 0; fonts && i < CFArrayGetCount(fonts); ++i) {
      const Ref<CFStringRef> style((CFStringRef)CTFontDescriptorCopyAttribute(
          (CTFontDescriptorRef)CFArrayGetValueAtIndex(fonts, i),
          kCTFontStyleNameAttribute));
      const std::wstring name = wideString(style);
      if (!name.empty() && std::find(out.begin(), out.end(), name) == out.end())
        out.push_back(name);
    }
    return out;
  }

  std::unique_ptr<Font> font(const std::wstring &family,
                             const std::wstring &style,
                             int size) const override {
    return std::unique_ptr<Font>(
        new AppleFont(Ref<CTFontRef>(CTFontCreateWithFontDescriptor(
            descriptorOf(family, style), std::max(1, size), nullptr))));
  }
};

}  // namespace

Service *textOutlinesOfApple() {
  static AppleOutlines service;
  return &service;
}
