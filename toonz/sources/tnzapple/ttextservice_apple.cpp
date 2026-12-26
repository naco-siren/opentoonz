#include "ttextservice_apple.h"

#include "ttextservice.h"

#include "tfilepath.h"

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>
#include <ImageIO/ImageIO.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Holds a Core Foundation object that it was handed with a reference.
template <class T>
class Ref {
  T m_ref;

public:
  explicit Ref(T ref = nullptr) : m_ref(ref) {}
  Ref(const Ref &other) : m_ref(other.m_ref) {
    if (m_ref) CFRetain(m_ref);
  }
  Ref(Ref &&other) : m_ref(other.m_ref) { other.m_ref = nullptr; }
  Ref &operator=(Ref other) {
    std::swap(m_ref, other.m_ref);
    return *this;
  }
  ~Ref() {
    if (m_ref) CFRelease(m_ref);
  }
  operator T() const { return m_ref; }
};

Ref<CFStringRef> string(const std::wstring &s) {
  static_assert(sizeof(wchar_t) == 4, "wchar_t is UTF-32 here");
  return Ref<CFStringRef>(CFStringCreateWithBytes(
      nullptr, (const UInt8 *)s.data(), CFIndex(s.size() * sizeof(wchar_t)),
      kCFStringEncodingUTF32LE, false));
}

std::wstring wide(CFStringRef s) {
  if (!s) return std::wstring();
  const CFRange all = CFRangeMake(0, CFStringGetLength(s));
  CFIndex bytes     = 0;
  CFStringGetBytes(s, all, kCFStringEncodingUTF32LE, 0, false, nullptr, 0,
                   &bytes);
  std::wstring out(size_t(bytes) / sizeof(wchar_t), L'\0');
  CFStringGetBytes(s, all, kCFStringEncodingUTF32LE, 0, false, (UInt8 *)&out[0],
                   bytes, nullptr);
  return out;
}

//-----------------------------------------------------------------------------
// Fonts

// What a TTextService::Font comes to, as QFont would have it.
struct Resolved {
  std::wstring family;  // empty: the system's own
  double points = 12;   // a point is a pixel, as on the desktop's macOS
  int pixels    = -1;   // the size, if it was given in pixels
  int weight    = 50;   // QFont's scale, 0 to 99
  bool italic   = false;

  double size() const { return pixels > 0 ? pixels : points; }
};

std::vector<std::wstring> fields(const std::wstring &s) {
  std::vector<std::wstring> out(1);
  for (wchar_t c : s)
    if (c == L',')
      out.emplace_back();
    else
      out.back() += c;
  return out;
}

double number(const std::wstring &s, double otherwise) {
  wchar_t *end   = nullptr;
  const double x = std::wcstod(s.c_str(), &end);
  return end == s.c_str() ? otherwise : x;
}

Resolved resolve(const TTextService::Font &font) {
  Resolved r;
  if (!font.description.empty()) {
    // family, points, pixels, style hint, weight, italic, ...
    const std::vector<std::wstring> f = fields(font.description);
    r.family                          = f[0];
    if (f.size() > 1 && number(f[1], -1) > 0) r.points = number(f[1], 12);
    if (f.size() > 2) r.pixels = (int)number(f[2], -1);
    if (f.size() > 4) r.weight = (int)number(f[4], 50);
    if (f.size() > 5) r.italic = number(f[5], 0) != 0;
  } else if (font.familyAndPointSize) {
    r.family = font.family;
    if (font.pointSize > 0) r.points = font.pointSize;
  } else if (font.hasFamily)
    r.family = font.family;
  if (font.pixelSize > 0) r.pixels = font.pixelSize;
  if (font.weight >= 0) r.weight = font.weight;
  if (font.bold) r.weight = 75;
  if (font.italic) r.italic = true;
  return r;
}

// From QFont's weights to Core Text's, -1 to 1.
double coreTextWeight(int weight) {
  static const double table[][2] = {
      {0, -0.8}, {12, -0.6}, {25, -0.4}, {50, 0},    {57, 0.23},
      {63, 0.3}, {75, 0.4},  {81, 0.56}, {87, 0.62}, {99, 0.62}};
  for (size_t i = 1; i < sizeof table / sizeof *table; ++i)
    if (weight <= table[i][0]) {
      const double t =
          (weight - table[i - 1][0]) / (table[i][0] - table[i - 1][0]);
      return table[i - 1][1] + t * (table[i][1] - table[i - 1][1]);
    }
  return 0.62;
}

Ref<CTFontRef> systemFont(double size) {
  return Ref<CTFontRef>(
      CTFontCreateUIFontForLanguage(kCTFontUIFontSystem, size, nullptr));
}

std::wstring systemFamily() {
  static const std::wstring family =
      wide(Ref<CFStringRef>(CTFontCopyFamilyName(systemFont(12))));
  return family;
}

Ref<CTFontRef> coreTextFont(const Resolved &r) {
  Ref<CTFontRef> font;
  if (r.family.empty() || r.family == systemFamily())
    font = systemFont(r.size());
  else {
    const Ref<CFStringRef> family = string(r.family);
    const void *keys[]            = {kCTFontFamilyNameAttribute};
    const void *values[]          = {(CFStringRef)family};
    const Ref<CFDictionaryRef> attributes(CFDictionaryCreate(
        nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
        &kCFTypeDictionaryValueCallBacks));
    const Ref<CTFontDescriptorRef> descriptor(
        CTFontDescriptorCreateWithAttributes(attributes));
    font = Ref<CTFontRef>(
        CTFontCreateWithFontDescriptor(descriptor, r.size(), nullptr));
  }
  if (r.weight == 50 && !r.italic) return font;

  // Bold and slanted as the family has them. Then the weight itself, for
  // the families that have more than two.
  const CTFontSymbolicTraits style = (r.italic ? kCTFontTraitItalic : 0) |
                                     (r.weight >= 63 ? kCTFontTraitBold : 0);
  if (style) {
    Ref<CTFontRef> styled(CTFontCreateCopyWithSymbolicTraits(
        font, r.size(), nullptr, style, kCTFontTraitItalic | kCTFontTraitBold));
    if (styled) font = styled;
  }
  if (r.weight == 50 || r.weight == 75) return font;
  const double weight = coreTextWeight(r.weight);
  const Ref<CFNumberRef> weightNumber(
      CFNumberCreate(nullptr, kCFNumberDoubleType, &weight));
  const void *traitKeys[]   = {kCTFontWeightTrait};
  const void *traitValues[] = {(CFNumberRef)weightNumber};
  const Ref<CFDictionaryRef> traits(CFDictionaryCreate(
      nullptr, traitKeys, traitValues, 1, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
  const void *keys[]   = {kCTFontTraitsAttribute};
  const void *values[] = {(CFDictionaryRef)traits};
  const Ref<CFDictionaryRef> attributes(CFDictionaryCreate(
      nullptr, keys, values, 1, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
  const Ref<CTFontDescriptorRef> wanted(
      CTFontDescriptorCreateWithAttributes(attributes));
  Ref<CTFontRef> styled(
      CTFontCreateCopyWithAttributes(font, r.size(), nullptr, wanted));
  return styled ? styled : font;
}

//-----------------------------------------------------------------------------
// Lines of text

struct FontMeasures {
  double ascent, descent, leading;
  explicit FontMeasures(CTFontRef font)
      : ascent(std::ceil(CTFontGetAscent(font)))
      , descent(std::ceil(CTFontGetDescent(font)))
      , leading(std::max(0.0, std::ceil(CTFontGetLeading(font)))) {}
  double height() const { return ascent + descent; }
};

Ref<CFAttributedStringRef> attributed(CTFontRef font,
                                      const std::wstring &text) {
  const void *keys[]   = {kCTFontAttributeName,
                          kCTForegroundColorFromContextAttributeName};
  const void *values[] = {font, kCFBooleanTrue};
  const Ref<CFDictionaryRef> attributes(CFDictionaryCreate(
      nullptr, keys, values, 2, &kCFTypeDictionaryKeyCallBacks,
      &kCFTypeDictionaryValueCallBacks));
  return Ref<CFAttributedStringRef>(
      CFAttributedStringCreate(nullptr, string(text), attributes));
}

Ref<CTLineRef> lineOf(CTFontRef font, const std::wstring &text) {
  return Ref<CTLineRef>(
      CTLineCreateWithAttributedString(attributed(font, text)));
}

double widthOf(CTLineRef line) {
  return CTLineGetTypographicBounds(line, nullptr, nullptr, nullptr);
}

struct PlacedLine {
  Ref<CTLineRef> line;
  double x, baseline, width;
};

struct Layout {
  std::vector<PlacedLine> lines;
  TTextService::Rect bounds;
};

// Text in a rectangle: one line to a line of the text, or more when they are
// to be wrapped at its width.
Layout layOut(CTFontRef font, const TTextService::Rect &rect, int alignment,
              const std::wstring &text) {
  Layout layout;
  std::vector<std::pair<Ref<CTLineRef>, bool>> lines;  // and: wrapped after it
  size_t from = 0;
  for (;;) {
    const size_t to         = text.find(L'\n', from);
    const std::wstring part = text.substr(from, to - from);
    if ((alignment & TTextService::TextWordWrap) && !part.empty() &&
        rect.width > 0) {
      const Ref<CFAttributedStringRef> s = attributed(font, part);
      const Ref<CTTypesetterRef> setter(
          CTTypesetterCreateWithAttributedString(s));
      const CFIndex length = CFAttributedStringGetLength(s);
      for (CFIndex at = 0; at < length;) {
        const CFIndex n = std::max<CFIndex>(
            1, CTTypesetterSuggestLineBreak(setter, at, rect.width));
        lines.emplace_back(
            Ref<CTLineRef>(CTTypesetterCreateLine(setter, CFRangeMake(at, n))),
            at + n < length);
        at += n;
      }
    } else
      lines.emplace_back(lineOf(font, part), false);
    if (to == std::wstring::npos) break;
    from = to + 1;
  }

  const FontMeasures measures(font);
  const double step   = measures.height() + measures.leading;
  const double height = step * (lines.size() - 1) + measures.height();
  double y            = rect.y;
  if (alignment & TTextService::AlignBottom)
    y += rect.height - height;
  else if (alignment & TTextService::AlignVCenter)
    y += 0.5 * (rect.height - height);

  double left = 0, right = 0;
  for (size_t i = 0; i < lines.size(); ++i) {
    Ref<CTLineRef> line = lines[i].first;
    double width = widthOf(line) - CTLineGetTrailingWhitespaceWidth(line);
    if ((alignment & TTextService::AlignJustify) && lines[i].second) {
      Ref<CTLineRef> justified(
          CTLineCreateJustifiedLine(line, 1.0, rect.width));
      if (justified) line = justified, width = rect.width;
    }
    double x = rect.x;
    if (alignment & TTextService::AlignRight)
      x += rect.width - width;
    else if (alignment & TTextService::AlignHCenter)
      x += 0.5 * (rect.width - width);
    layout.lines.push_back({line, x, y + step * i + measures.ascent, width});
    left  = i ? std::min(left, x) : x;
    right = i ? std::max(right, x + width) : x + width;
  }
  layout.bounds = {left, y, right - left, height};
  return layout;
}

//-----------------------------------------------------------------------------

class AppleImage final : public TTextService::Image {
public:
  Ref<CGImageRef> m_image;
  explicit AppleImage(Ref<CGImageRef> image) : m_image(image) {}
  int width() const override {
    return m_image ? (int)CGImageGetWidth(m_image) : 0;
  }
  int height() const override {
    return m_image ? (int)CGImageGetHeight(m_image) : 0;
  }
};

unsigned char premultiply(int c, int m) { return (c * m + 127) / 255; }

// Draws into a premultiplied copy of the raster: Core Graphics draws on no
// other. At the end the pixels it changed are written back.
class ApplePainter final : public TTextService::Painter {
  TRaster32P m_raster;
  bool m_premultiplied;
  int m_lx, m_ly;
  std::vector<unsigned char> m_before, m_bytes;  // b g r a, by rows
  CGContextRef m_context = nullptr;

  Ref<CTFontRef> m_font = coreTextFont(Resolved());
  bool m_hasPen = true, m_hasBrush = false, m_antialiasing = false;
  TTextService::Pen m_pen;
  TPixel32 m_brush;

  static void setColor(CGContextRef c, const TPixel32 &p, bool stroke) {
    if (stroke)
      CGContextSetRGBStrokeColor(c, p.r / 255.0, p.g / 255.0, p.b / 255.0,
                                 p.m / 255.0);
    else
      CGContextSetRGBFillColor(c, p.r / 255.0, p.g / 255.0, p.b / 255.0,
                               p.m / 255.0);
  }

  // Fills and strokes the current path. A line that is not antialiased runs
  // through the middle of the pixels its coordinates name.
  void paintPath(CGPathRef path, bool closed) {
    CGContextSaveGState(m_context);
    CGContextSetShouldAntialias(m_context, m_antialiasing);
    if (m_hasBrush && closed) {
      setColor(m_context, m_brush, false);
      CGContextAddPath(m_context, path);
      CGContextEOFillPath(m_context);
    }
    if (m_hasPen) {
      if (!m_antialiasing) CGContextTranslateCTM(m_context, 0.5, 0.5);
      setColor(m_context, m_pen.color, true);
      CGContextSetLineWidth(m_context, m_pen.width > 0 ? m_pen.width : 1);
      CGContextSetLineCap(m_context,
                          m_pen.roundCap ? kCGLineCapRound : kCGLineCapSquare);
      CGContextSetLineJoin(
          m_context, m_pen.miterJoin ? kCGLineJoinMiter : kCGLineJoinBevel);
      CGContextAddPath(m_context, path);
      CGContextStrokePath(m_context);
    }
    CGContextRestoreGState(m_context);
  }

  void paintPoints(const TTextService::Point *points, int count, bool closed) {
    if (count < 1) return;
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, nullptr, points[0].x, points[0].y);
    for (int i = 1; i < count; ++i)
      CGPathAddLineToPoint(path, nullptr, points[i].x, points[i].y);
    if (closed) CGPathCloseSubpath(path);
    paintPath(path, closed);
    CGPathRelease(path);
  }

  void drawLineOfText(CTLineRef line, double x, double baseline) {
    // the pen's colour; glyphs stand up in coordinates whose y goes down
    setColor(m_context, m_pen.color, false);
    CGContextSetTextMatrix(m_context, CGAffineTransformMakeScale(1, -1));
    CGContextSetTextPosition(m_context, x, baseline);
    CTLineDraw(line, m_context);
  }

public:
  ApplePainter(const TRaster32P &raster, bool premultiplied)
      : m_raster(raster)
      , m_premultiplied(premultiplied)
      , m_lx(raster->getLx())
      , m_ly(raster->getLy())
      , m_bytes(size_t(m_lx) * m_ly * 4) {
    m_pen.color = TPixel32::Black;
    m_raster->lock();
    // rows without padding, as ttextservice.h says
    const TPixel32 *from = (const TPixel32 *)raster->getRawData();
    for (size_t i = 0; i < size_t(m_lx) * m_ly; ++i) {
      const TPixel32 &p = from[i];
      unsigned char *to = &m_bytes[4 * i];
      to[0]             = premultiplied ? p.b : premultiply(p.b, p.m);
      to[1]             = premultiplied ? p.g : premultiply(p.g, p.m);
      to[2]             = premultiplied ? p.r : premultiply(p.r, p.m);
      to[3]             = p.m;
    }
    m_before                    = m_bytes;
    const CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
    m_context                   = CGBitmapContextCreate(
        m_bytes.data(), m_lx, m_ly, 8, size_t(m_lx) * 4, space,
        (CGBitmapInfo)kCGImageAlphaPremultipliedFirst |
            kCGBitmapByteOrder32Little);
    CGColorSpaceRelease(space);
    // from the first byte, y down
    CGContextTranslateCTM(m_context, 0, m_ly);
    CGContextScaleCTM(m_context, 1, -1);
    // grey levels: the raster is composited later, over anything
    CGContextSetShouldSmoothFonts(m_context, false);
  }

  ~ApplePainter() override {
    CGContextFlush(m_context);
    CGContextRelease(m_context);
    TPixel32 *to = (TPixel32 *)m_raster->getRawData();
    for (size_t i = 0; i < size_t(m_lx) * m_ly; ++i) {
      const unsigned char *p = &m_bytes[4 * i];
      if (!std::memcmp(p, &m_before[4 * i], 4)) continue;
      const int m        = p[3];
      const auto channel = [&](int c) {
        return m_premultiplied || m == 0 ? c
                                         : std::min(255, (c * 255 + m / 2) / m);
      };
      to[i] = TPixel32(channel(p[2]), channel(p[1]), channel(p[0]), m);
    }
    m_raster->unlock();
  }

  void setFont(const TTextService::Font &font) override {
    m_font = coreTextFont(resolve(font));
  }
  void setPen(const TPixel32 &color) override {
    m_pen       = TTextService::Pen();
    m_pen.color = color;
    m_hasPen    = true;
  }
  void setPen(const TTextService::Pen &pen) override {
    m_pen    = pen;
    m_hasPen = true;
  }
  void setNoPen() override { m_hasPen = false; }
  void setBrush(const TPixel32 &color) override {
    m_brush    = color;
    m_hasBrush = true;
  }
  void setNoBrush() override { m_hasBrush = false; }
  void setAntialiasing(bool on) override { m_antialiasing = on; }
  void flipVertically(int height) override {
    translate(0, height);
    scale(1, -1);
  }
  void translate(double dx, double dy) override {
    CGContextTranslateCTM(m_context, dx, dy);
  }
  void scale(double sx, double sy) override {
    CGContextScaleCTM(m_context, sx, sy);
  }

  void drawRect(int x, int y, int width, int height) override {
    drawRect(TTextService::Rect{double(x), double(y), double(width),
                                double(height)});
  }
  void drawRect(const TTextService::Rect &r) override {
    const TTextService::Point corners[4] = {{r.x, r.y},
                                            {r.x + r.width, r.y},
                                            {r.x + r.width, r.y + r.height},
                                            {r.x, r.y + r.height}};
    paintPoints(corners, 4, true);
  }
  void drawLine(const TTextService::Point &a,
                const TTextService::Point &b) override {
    const TTextService::Point ends[2] = {a, b};
    paintPoints(ends, 2, false);
  }
  void drawPolyline(const TTextService::Point *points, int count) override {
    paintPoints(points, count, false);
  }
  void drawPolygon(const TTextService::Point *points, int count) override {
    paintPoints(points, count, true);
  }
  void drawEllipse(const TTextService::Rect &r) override {
    const CGPathRef path = CGPathCreateWithEllipseInRect(
        CGRectMake(r.x, r.y, r.width, r.height), nullptr);
    paintPath(path, true);
    CGPathRelease(path);
  }
  void fillRect(int x, int y, int width, int height,
                const TPixel32 &color) override {
    setColor(m_context, color, false);
    CGContextFillRect(m_context, CGRectMake(x, y, width, height));
  }

  void drawText(const TTextService::Rect &rect, int alignment,
                const std::wstring &text) override {
    if (!m_hasPen || text.empty()) return;
    const Layout layout = layOut(m_font, rect, alignment, text);
    CGContextSaveGState(m_context);
    // text stays in its rectangle, as a QPainter's does
    if (!(alignment & TTextService::TextDontClip))
      CGContextClipToRect(m_context,
                          CGRectMake(rect.x, rect.y, rect.width, rect.height));
    for (const PlacedLine &l : layout.lines)
      drawLineOfText(l.line, l.x, l.baseline);
    CGContextRestoreGState(m_context);
  }
  void drawText(int x, int y, const std::wstring &text) override {
    if (m_hasPen && !text.empty()) drawLineOfText(lineOf(m_font, text), x, y);
  }

  void drawImage(const TTextService::Rect &rect,
                 const TTextService::Image &image) override {
    const Ref<CGImageRef> &cgImage =
        static_cast<const AppleImage &>(image).m_image;
    if (!cgImage) return;
    CGContextSaveGState(m_context);
    // Core Graphics puts an image's first row at the greatest y
    CGContextTranslateCTM(m_context, rect.x, rect.y + rect.height);
    CGContextScaleCTM(m_context, 1, -1);
    CGContextDrawImage(m_context, CGRectMake(0, 0, rect.width, rect.height),
                       cgImage);
    CGContextRestoreGState(m_context);
  }

  int fontHeight() const override { return (int)FontMeasures(m_font).height(); }
  int horizontalAdvance(const std::wstring &text) const override {
    return text.empty() ? 0 : (int)std::lround(widthOf(lineOf(m_font, text)));
  }
};

//-----------------------------------------------------------------------------

class AppleService final : public TTextService::Service {
public:
  std::wstring defaultFontFamily() const override { return systemFamily(); }

  TTextService::Rect boundingRect(const TTextService::Font &font,
                                  const TTextService::Rect &rect, int alignment,
                                  const std::wstring &text) const override {
    if (text.empty()) return {rect.x, rect.y, 0, 0};
    return layOut(coreTextFont(resolve(font)), rect, alignment, text).bounds;
  }

  TTextService::Metrics metrics(const TTextService::Font &font,
                                const std::wstring &text) const override {
    const Ref<CTFontRef> f = coreTextFont(resolve(font));
    const FontMeasures measures(f);
    TTextService::Metrics m;
    m.ascent = (int)measures.ascent;
    m.height = (int)measures.height();
    if (!text.empty())
      m.horizontalAdvance = (int)std::lround(widthOf(lineOf(f, text)));
    return m;
  }

  TTextService::Rect textBounds(const TTextService::Font &font,
                                const std::wstring &text) const override {
    // the height of the line, not of its glyphs: as Qt has it for Core Text
    const Ref<CTFontRef> f = coreTextFont(resolve(font));
    const FontMeasures measures(f);
    return {0, -std::round(measures.ascent),
            text.empty() ? 0 : std::round(widthOf(lineOf(f, text))),
            std::round(measures.height())};
  }

  std::wstring fontDescription(const TTextService::Font &font) const override {
    const Resolved r = resolve(font);
    wchar_t numbers[96];
    // points, pixels, style hint (any), weight, italic, underline, strike
    // out, fixed pitch, raw mode
    std::swprintf(numbers, 96, L",%g,%d,5,%d,%d,0,0,0,0",
                  r.pixels > 0 ? -1.0 : r.points, r.pixels, r.weight,
                  r.italic ? 1 : 0);
    return (r.family.empty() ? systemFamily() : r.family) + numbers;
  }

  int fontPixelSize(const TTextService::Font &font) const override {
    return resolve(font).pixels;
  }

  std::unique_ptr<TTextService::Image> readImage(
      const TFilePath &path) const override {
    Ref<CGImageRef> image;
    const Ref<CFStringRef> name = string(path.getWideString());
    const Ref<CFURLRef> url(CFURLCreateWithFileSystemPath(
        nullptr, name, kCFURLPOSIXPathStyle, false));
    if (url) {
      const Ref<CGImageSourceRef> source(
          CGImageSourceCreateWithURL(url, nullptr));
      if (source)
        image = Ref<CGImageRef>(
            CGImageSourceCreateImageAtIndex(source, 0, nullptr));
    }
    return std::unique_ptr<TTextService::Image>(new AppleImage(image));
  }

  std::unique_ptr<TTextService::Painter> paintOn(
      const TRaster32P &raster, bool premultiplied) const override {
    if (!raster || raster->getLx() <= 0 || raster->getLy() <= 0) return nullptr;
    return std::unique_ptr<TTextService::Painter>(
        new ApplePainter(raster, premultiplied));
  }

  std::wstring formatDate(long long msecsSinceEpoch, bool withTime,
                          const std::string &localeName) const override {
    const Ref<CFLocaleRef> locale(
        localeName.empty()
            ? CFLocaleCopyCurrent()
            : CFLocaleCreate(nullptr, string(std::wstring(localeName.begin(),
                                                          localeName.end()))));
    const Ref<CFDateFormatterRef> formatter(CFDateFormatterCreate(
        nullptr, locale, kCFDateFormatterFullStyle,
        withTime ? kCFDateFormatterLongStyle : kCFDateFormatterNoStyle));
    const CFAbsoluteTime at =
        msecsSinceEpoch / 1000.0 - kCFAbsoluteTimeIntervalSince1970;
    return wide(Ref<CFStringRef>(
        CFDateFormatterCreateStringWithAbsoluteTime(nullptr, formatter, at)));
  }
};

}  // namespace

//-----------------------------------------------------------------------------

TTextService::Service *textServiceOfApple() {
  static AppleService service;
  return &service;
}
