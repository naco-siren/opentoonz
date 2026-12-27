// The desktop's TTextOutlines (ttextoutlines.h): letters from QRawFont, texts
// with a format from QTextDocument. The type tool did this itself before
// (section 6.4 of doc/nexttoonz_native_shell_tools.md), in the same way.

#include "qtservices.h"
#include "tnzqt.h"

#include "ttextoutlines.h"

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QImage>
#include <QPaintEngine>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QRawFont>
#include <QRegularExpression>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextLayout>

#include <cmath>
#include <cstring>

using namespace TTextOutlines;

namespace {

QString toQString(const std::wstring &s) { return QString::fromStdWString(s); }

std::vector<std::wstring> toStrings(const QStringList &list) {
  std::vector<std::wstring> out;
  for (const QString &s : list) out.push_back(s.toStdWString());
  return out;
}

// Qt's y goes down.
TPointD up(const QPainterPath::Element &e) { return TPointD(e.x, -e.y); }

Path fromQt(const QPainterPath &path) {
  Path out;
  out.winding = path.fillRule() == Qt::WindingFill;
  for (int i = 0; i < path.elementCount(); ++i) {
    const QPainterPath::Element e = path.elementAt(i);
    if (e.type == QPainterPath::MoveToElement)
      out.moveTo(up(e));
    else if (e.type == QPainterPath::LineToElement)
      out.lineTo(up(e));
    else if (e.type == QPainterPath::CurveToElement &&
             i + 2 < path.elementCount()) {
      out.cubicTo(up(e), up(path.elementAt(i + 1)), up(path.elementAt(i + 2)));
      i += 2;
    }
  }
  return out;
}

// As ink is kept: the bottom row first.
TRasterGR8P fromQt(const QImage &image) {
  if (image.isNull()) return TRasterGR8P();
  TRasterGR8P out(image.width(), image.height());
  for (int y = 0; y < image.height(); ++y)
    std::memcpy(out->pixels(y), image.constScanLine(image.height() - 1 - y),
                image.width());
  return out;
}

//-----------------------------------------------------------------------------

class QtFont final : public Font {
  QFont m_font;
  QRawFont m_raw;
  QFontMetrics m_metrics;

  // a letter of its own, two units of UTF-16 beyond the first plane
  static QString text(wchar_t c) {
    return QString::fromStdWString(std::wstring(1, c));
  }

  bool glyphOf(wchar_t character, quint32 &glyph) const {
    const QVector<quint32> glyphs =
        m_raw.glyphIndexesForString(text(character));
    if (glyphs.isEmpty()) return false;
    glyph = glyphs[0];
    return true;
  }

public:
  explicit QtFont(const QFont &font)
      : m_font(font), m_raw(QRawFont::fromFont(font)), m_metrics(font) {}

  Metrics metrics() const override {
    Metrics m;
    m.ascent           = m_metrics.ascent();
    m.descent          = m_metrics.descent();
    m.height           = m_metrics.height();
    m.lineSpacing      = m_metrics.lineSpacing();
    m.averageCharWidth = m_metrics.averageCharWidth();
    return m;
  }

  int advance(wchar_t character) const override {
    const QString s = text(character);
    return s.size() == 1 ? m_metrics.horizontalAdvance(s[0])
                         : m_metrics.horizontalAdvance(s);
  }

  Path outline(wchar_t character) const override {
    quint32 glyph;
    if (!glyphOf(character, glyph)) return Path();
    return fromQt(m_raw.pathForGlyph(glyph));
  }

  TRasterGR8P picture(wchar_t character) const override {
    quint32 glyph;
    if (!glyphOf(character, glyph)) return TRasterGR8P();
    const int height = m_raw.ascent() + m_raw.descent();

    // alphaMapForGlyph() with a space returns an invalid QImage (upstream's
    // issue 3604).
    const QString s = text(character);
    if (s[0].isSpace()) {
      QImage space(advance(character), height, QImage::Format_Grayscale8);
      space.fill(255);
      return fromQt(space);
    }
    const QImage image =
        m_raw.alphaMapForGlyph(glyph, QRawFont::PixelAntialiasing);
    if (image.format() != QImage::Format_Indexed8 &&
        image.format() != QImage::Format_Alpha8)
      throw TException(L"bad QImage format " +
                       std::to_wstring((int)image.format()));

    QImage line(image.width(), height, QImage::Format_Grayscale8);
    line.fill(255);
    QPainter painter(&line);
    painter.drawImage(0, m_raw.boundingRect(glyph).top() + m_raw.ascent(),
                      image);
    painter.end();
    return fromQt(line);
  }
};

//-----------------------------------------------------------------------------

class OutlinePaintEngine final : public QPaintEngine {
public:
  QList<QPainterPath> paths;

  OutlinePaintEngine() : QPaintEngine(QPaintEngine::AllFeatures) {}
  bool begin(QPaintDevice *) override {
    setActive(true);
    return true;
  }
  bool end() override {
    setActive(false);
    return true;
  }
  Type type() const override { return User; }
  void updateState(const QPaintEngineState &) override {}

  void drawPath(const QPainterPath &path) override {
    const QBrush brush         = painter()->brush();
    const QPen pen             = painter()->pen();
    const QTransform transform = painter()->worldTransform();
    if (brush.style() != Qt::NoBrush && brush.color() == QColor(Qt::black))
      paths.append(transform.map(path));
    if (pen.style() != Qt::NoPen && pen.color() == QColor(Qt::black)) {
      QPainterPathStroker stroker;
      stroker.setWidth(pen.widthF() > 0 ? pen.widthF() : 1);
      stroker.setCapStyle(pen.capStyle());
      stroker.setJoinStyle(pen.joinStyle());
      if (pen.style() != Qt::SolidLine)
        stroker.setDashPattern(pen.dashPattern());
      paths.append(transform.map(stroker.createStroke(path)));
    }
  }

  void drawPolygon(const QPointF *points, int count,
                   PolygonDrawMode mode) override {
    if (count < 1) return;
    QPainterPath path(points[0]);
    for (int i = 1; i < count; ++i) path.lineTo(points[i]);
    if (mode != PolylineMode) path.closeSubpath();
    path.setFillRule(mode == WindingMode ? Qt::WindingFill : Qt::OddEvenFill);
    drawPath(path);
  }

  // QTextDocument's default text painting becomes glyph outlines through
  // QPaintEngine::drawTextItem, including shaping and per-run font styles.
  void drawPixmap(const QRectF &, const QPixmap &, const QRectF &) override {}
};

class OutlinePaintDevice final : public QPaintDevice {
  mutable OutlinePaintEngine m_engine;

public:
  QPaintEngine *paintEngine() const override { return &m_engine; }
  const QList<QPainterPath> &paths() const { return m_engine.paths; }

protected:
  int metric(PaintDeviceMetric metric) const override {
    switch (metric) {
    case PdmWidth:
    case PdmHeight:
      return 32768;
    case PdmWidthMM:
    case PdmHeightMM:
      return 8670;
    case PdmDpiX:
    case PdmDpiY:
    case PdmPhysicalDpiX:
    case PdmPhysicalDpiY:
      return 96;
    case PdmDepth:
      return 32;
    case PdmNumColors:
      return 0;
    case PdmDevicePixelRatio:
      return 1;
#if QT_VERSION >= QT_VERSION_CHECK(5, 6, 0)
    case PdmDevicePixelRatioScaled:
      return QPaintDevice::devicePixelRatioFScale();
#endif
    }
    return 0;
  }
};

class TextDocument final : public QTextDocument {
protected:
  // Text placement never embeds image resources from imported documents.
  QVariant loadResource(int, const QUrl &) override { return QVariant(); }
};

QString preserveMarkdownLineBreaks(const QString &source) {
  QStringList lines = source.split('\n');
  QChar fence;
  int fenceLength = 0;
  const QRegularExpression fencePattern(QStringLiteral("^(`{3,}|~{3,})"));
  for (int i = 0; i + 1 < lines.size(); ++i) {
    const QString trimmed               = lines[i].trimmed();
    const QRegularExpressionMatch match = fencePattern.match(trimmed);
    if (match.hasMatch()) {
      const QString marker = match.captured(1);
      if (fence.isNull()) {
        fence       = marker[0];
        fenceLength = marker.size();
      } else if (marker[0] == fence && marker.size() >= fenceLength &&
                 trimmed.mid(marker.size()).trimmed().isEmpty()) {
        fence = QChar();
      }
      continue;
    }
    if (!fence.isNull() || trimmed.isEmpty() ||
        lines[i].startsWith(QStringLiteral("    ")) ||
        lines[i].startsWith('\t') || lines[i].endsWith(QStringLiteral("  ")) ||
        trimmed.endsWith('\\') || lines[i + 1].trimmed().isEmpty())
      continue;
    lines[i] += QStringLiteral("  ");
  }
  return lines.join('\n');
}

//-----------------------------------------------------------------------------

bool layOutWithQt(const Document &entry, Layout &result) {
  result = Layout();
  TextDocument document;
  const QFont font = QFontDatabase().font(toQString(entry.family),
                                          toQString(entry.style), entry.size);
  document.setDefaultFont(font);
  document.setDocumentMargin(0);
  OutlinePaintDevice device;
  document.documentLayout()->setPaintDevice(&device);
  document.setUseDesignMetrics(true);
  const QString source = toQString(entry.source);
  if (entry.markdown) {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
    document.setMarkdown(
        entry.preserveLineBreaks ? preserveMarkdownLineBreaks(source) : source,
        QTextDocument::MarkdownFeatures(QTextDocument::MarkdownDialectGitHub) |
            QTextDocument::MarkdownNoHTML);
#else
    return false;
#endif
  } else {
    document.setPlainText(source);
  }

  // All text uses the selected palette style. Preserve font/paragraph
  // formatting, but omit document backgrounds and link-specific colors.
  QTextCursor cursor(&document);
  cursor.select(QTextCursor::Document);
  QTextCharFormat characterFormat;
  characterFormat.setForeground(Qt::black);
  characterFormat.setBackground(Qt::NoBrush);
  cursor.mergeCharFormat(characterFormat);
  QTextBlockFormat blockFormat;
  blockFormat.setBackground(Qt::NoBrush);
  cursor.mergeBlockFormat(blockFormat);
  document.setTextWidth(-1);
  document.size();  // Lay out before reading the first line's baseline.
  const QTextBlock firstBlock    = document.begin();
  const QTextLayout *firstLayout = firstBlock.layout();
  qreal baseline                 = 0;
  if (firstLayout && firstLayout->lineCount()) {
    const QTextLine line = firstLayout->lineAt(0);
    baseline = document.documentLayout()->blockBoundingRect(firstBlock).top() +
               line.y() + line.ascent();
  }

  QPainter painter(&device);
  painter.setRenderHint(QPainter::TextAntialiasing);
  // As drawContents() does, but the marks of lists come in the palette's
  // colour, which is the interface's; only what is black counts.
  QAbstractTextDocumentLayout::PaintContext context;
  context.palette.setColor(QPalette::Text, Qt::black);
  document.documentLayout()->draw(&painter, context);
  painter.end();
  QTransform transform;
  if (entry.vertical) transform.rotate(90);
  transform.translate(0, -baseline);
  QRectF bounds;
  for (const QPainterPath &path : device.paths()) {
    if (path.isEmpty()) continue;
    const QPainterPath outline = transform.map(path);
    result.paths.push_back(fromQt(outline));
    bounds = bounds.united(outline.boundingRect());
  }
  result.bounds =
      TRectD(bounds.left(), -bounds.bottom(), bounds.right(), -bounds.top());
  return true;
}

TRasterGR8P pictureWithQt(const Layout &layout, TPoint &position) {
  if (layout.paths.empty()) return TRasterGR8P();
  const QRectF box = QRectF(QPointF(layout.bounds.x0, -layout.bounds.y1),
                            QPointF(layout.bounds.x1, -layout.bounds.y0))
                         .adjusted(-1, -1, 1, 1);
  if (!std::isfinite(box.width()) || !std::isfinite(box.height()) ||
      box.width() > 32768 || box.height() > 32768 ||
      std::abs(box.left()) > 100000000 || std::abs(box.top()) > 100000000)
    return TRasterGR8P();
  const QRect rasterBounds = box.toAlignedRect();
  if (qint64(rasterBounds.width()) * rasterBounds.height() > 16 * 1024 * 1024)
    return TRasterGR8P();
  QImage image(rasterBounds.size(), QImage::Format_Grayscale8);
  if (image.isNull()) return TRasterGR8P();
  image.fill(255);
  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  painter.setBrush(Qt::black);
  painter.translate(-rasterBounds.left(), -rasterBounds.top());
  for (const Path &path : layout.paths)
    painter.drawPath(TnzQt::toQPainterPath(path));
  painter.end();
  position =
      TPoint(rasterBounds.left(), -rasterBounds.top() - rasterBounds.height());
  return fromQt(image);
}

//-----------------------------------------------------------------------------

class QtOutlines final : public Service {
public:
  std::vector<std::wstring> families() const override {
    const QFontDatabase fonts;
    std::vector<std::wstring> out;
    for (const QString &family : fonts.families())
      if (!fonts.isPrivateFamily(family)) out.push_back(family.toStdWString());
    return out;
  }

  std::vector<std::wstring> styles(const std::wstring &family) const override {
    return toStrings(QFontDatabase().styles(toQString(family)));
  }

  std::unique_ptr<Font> font(const std::wstring &family,
                             const std::wstring &style,
                             int size) const override {
    // (of the style itself: families have more than a regular and a bold one)
    const QFont font =
        QFontDatabase().font(toQString(family), toQString(style), size);
    return std::unique_ptr<Font>(new QtFont(font));
  }

  bool layOut(const Document &document, Layout &layout) const override {
    return layOutWithQt(document, layout);
  }
  TRasterGR8P picture(const Layout &layout, TPoint &position) const override {
    return pictureWithQt(layout, position);
  }
};

}  // namespace

Service *textOutlinesWithQt() {
  static QtOutlines service;
  return &service;
}

QPainterPath TnzQt::toQPainterPath(const Path &path) {
  const auto down = [](const TPointD &p) { return QPointF(p.x, -p.y); };
  QPainterPath out;
  out.setFillRule(path.winding ? Qt::WindingFill : Qt::OddEvenFill);
  for (const Path::Element &e : path.elements) {
    if (e.op == Path::Op::Move)
      out.moveTo(down(e.p));
    else if (e.op == Path::Op::Line)
      out.lineTo(down(e.p));
    else
      out.cubicTo(down(e.c0), down(e.c1), down(e.p));
  }
  return out;
}
