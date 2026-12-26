#include "toonzqt/clipboarddata.h"
#include "toonzqt/gutil.h"
#include "tlevel_io.h"
#include "tpalette.h"
#include "trop.h"
#include "tropcm.h"
#include "tstream.h"
#include "tstroke.h"
#include "tvectorimage.h"

#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDataStream>
#include <QFile>
#include <QTemporaryDir>

#include <cstring>

namespace {
const char *const VectorClipboardFormat =
    "application/x-opentoonz-vector-selection-v2";
const char VectorClipboardMagic[]       = {'O', 'T', 'V', '2'};
constexpr int VectorClipboardHeaderSize = 4 + 4 + 32;
constexpr int MaxVectorClipboardSize    = 64 * 1024 * 1024;

QByteArray makeVectorClipboardPayload(const QByteArray &pliData) {
  QByteArray payload;
  payload.reserve(VectorClipboardHeaderSize + pliData.size());
  payload.append(VectorClipboardMagic, 4);
  const quint32 size = static_cast<quint32>(pliData.size());
  payload.append(static_cast<char>((size >> 24) & 0xff));
  payload.append(static_cast<char>((size >> 16) & 0xff));
  payload.append(static_cast<char>((size >> 8) & 0xff));
  payload.append(static_cast<char>(size & 0xff));
  payload.append(QCryptographicHash::hash(pliData, QCryptographicHash::Sha256));
  payload.append(pliData);
  return payload;
}

QByteArray vectorPliData(const QByteArray &payload) {
  if (payload.size() < VectorClipboardHeaderSize ||
      memcmp(payload.constData(), VectorClipboardMagic, 4) != 0)
    return QByteArray();

  const unsigned char *data =
      reinterpret_cast<const unsigned char *>(payload.constData());
  const quint32 size = (static_cast<quint32>(data[4]) << 24) |
                       (static_cast<quint32>(data[5]) << 16) |
                       (static_cast<quint32>(data[6]) << 8) |
                       static_cast<quint32>(data[7]);
  if (size == 0 || size > MaxVectorClipboardSize ||
      payload.size() != VectorClipboardHeaderSize + static_cast<int>(size))
    return QByteArray();

  const QByteArray pliData      = payload.mid(VectorClipboardHeaderSize);
  const QByteArray expectedHash = payload.mid(8, 32);
  if (QCryptographicHash::hash(pliData, QCryptographicHash::Sha256) !=
      expectedHash)
    return QByteArray();
  return pliData;
}

void setStrokesFormats(QMimeData *mime, const TVectorImageP &image) {
  if (!image || image->getStrokeCount() == 0) return;
  try {
    TRaster32P raster = image->render(false);
    if (raster) mime->setImageData(rasterToQImage(raster).copy());
  } catch (...) {
    // Native copy remains available when a rendering context cannot be made.
  }

  QTemporaryDir dir;
  if (!dir.isValid()) return;
  QString path = dir.filePath("selection.pli");
  try {
    // A split selection can retain internal state from its source image that
    // is not suitable for a standalone PLI. Rebuild it just as the custom
    // vector-brush exporter does before handing it to the PLI writer.
    TPaletteP palette           = new TPalette();
    TVectorImageP sourceCopy    = image->clone();
    TVectorImageP transferImage = new TVectorImage();
    transferImage->setPalette(palette.getPointer());
    transferImage->setAutocloseTolerance(image->getAutocloseTolerance());
    transferImage->mergeImage(sourceCopy, TAffine());
    transferImage->findRegions();
    if (transferImage->getStrokeCount() == 0) return;

    TLevelP level = new TLevel();
    level->setPalette(palette.getPointer());
    level->setFrame(TFrameId(1), transferImage);
    TLevelWriterP writer(TFilePath(path.toStdWString()));
    writer->save(level);
    writer = TLevelWriterP();  // The PLI writer finishes on destruction.
    QFile file(path);
    if (file.open(QIODevice::ReadOnly)) {
      const QByteArray pliData = file.readAll();
      if (!pliData.isEmpty() && pliData.size() <= MaxVectorClipboardSize)
        mime->setData(VectorClipboardFormat,
                      makeVectorClipboardPayload(pliData));
    }
  } catch (...) {
    // The image representation and in-process vector data still work.
  }
}

//-----------------------------------------------------------------------------

const char *const DrawingClipboardFormat =
    "application/x-opentoonz-raster-selection-v1";

// Keep the palette in the payload, so a Toonz raster selection can be pasted
// into another process without relying on pointers owned by the first one.
QByteArray paletteBytes(const TPaletteP &palette) {
  if (!palette) return QByteArray();
  QTemporaryDir dir;
  if (!dir.isValid()) return QByteArray();
  QString name = dir.filePath("selection.tpl");
  {
    TOStream os(TFilePath(name.toStdWString()));
    os << palette.getPointer();
  }
  QFile file(name);
  return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

TPaletteP paletteFromBytes(const QByteArray &bytes) {
  if (bytes.isEmpty()) return TPaletteP();
  QTemporaryDir dir;
  if (!dir.isValid()) return TPaletteP();
  QString name = dir.filePath("selection.tpl");
  QFile file(name);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
    return TPaletteP();
  file.close();
  TPersist *persist = nullptr;
  try {
    TIStream is(TFilePath(name.toStdWString()));
    is >> persist;
  } catch (...) {
    delete persist;
    return TPaletteP();
  }
  TPalette *palette = dynamic_cast<TPalette *>(persist);
  if (!palette) delete persist;
  return TPaletteP(palette);
}

QImage clipboardImage(const TRasterP &raster, const TPaletteP &palette) {
  if (!raster) return QImage();
  TRaster32P rgba = raster;
  if (!rgba) {
    rgba = TRaster32P(raster->getSize());
    if (TRasterCM32P cm = raster)
      TRop::convert(rgba, cm, palette);
    else
      TRop::convert(rgba, raster);
  }
  // The QImage returned by rasterToQImage borrows the raster's storage.
  return rasterToQImage(rgba).copy();
}

QByteArray encodeDrawing(const TRasterP &raster, const TPaletteP &palette,
                         double dpiX, double dpiY, const TRectD &bounds,
                         const TAffine &affine) {
  if (!raster || raster->getLx() <= 0 || raster->getLy() <= 0)
    return QByteArray();
  const bool cm          = (TRasterCM32P)raster;
  QByteArray paletteData = cm ? paletteBytes(palette) : QByteArray();
  if (cm && paletteData.isEmpty()) return QByteArray();
  QByteArray bytes;
  QDataStream stream(&bytes, QIODevice::WriteOnly);
  stream.setVersion(QDataStream::Qt_5_15);
  stream << quint32(1) << cm << dpiX << dpiY << bounds.x0 << bounds.y0
         << bounds.x1 << bounds.y1 << affine.a11 << affine.a12 << affine.a13
         << affine.a21 << affine.a22 << affine.a23 << paletteData;
  if (cm) {
    TRasterCM32P ras = raster;
    QByteArray pixels;
    QDataStream pixelStream(&pixels, QIODevice::WriteOnly);
    for (int y = 0; y < ras->getLy(); ++y)
      for (int x = 0; x < ras->getLx(); ++x)
        pixelStream << quint32(ras->pixels(y)[x].getValue());
    stream << ras->getLx() << ras->getLy() << qCompress(pixels);
  } else {
    stream << clipboardImage(raster, palette);
  }
  return stream.status() == QDataStream::Ok ? bytes : QByteArray();
}

//-----------------------------------------------------------------------------

void setDrawingFormats(QMimeData *mime, const RasterImageData &data) {
  const TRasterP ras = data.getRaster();
  if (!ras) return;
  TRectD bounds;
  for (const TStroke &stroke : data.getStrokes()) bounds += stroke.getBBox();
  if (bounds.isEmpty())
    bounds = TRectD(-ras->getLx() / 2.0, -ras->getLy() / 2.0,
                    ras->getLx() / 2.0, ras->getLy() / 2.0);
  const TPointD dpi = data.getDpi();
  mime->setImageData(clipboardImage(ras, data.getPalette()));
  const QByteArray payload = encodeDrawing(ras, data.getPalette(), dpi.x, dpi.y,
                                           bounds, data.getTransformation());
  if (!payload.isEmpty()) mime->setData(DrawingClipboardFormat, payload);
}

//-----------------------------------------------------------------------------

TStroke getStrokeByRect(TRectD r) {
  TStroke stroke;
  if (r.isEmpty()) return stroke;
  std::vector<TThickPoint> points;
  points.push_back(r.getP00());
  points.push_back((r.getP00() + r.getP01()) * 0.5);
  points.push_back(r.getP01());
  points.push_back((r.getP01() + r.getP11()) * 0.5);
  points.push_back(r.getP11());
  points.push_back((r.getP11() + r.getP10()) * 0.5);
  points.push_back(r.getP10());
  points.push_back((r.getP10() + r.getP00()) * 0.5);
  points.push_back(r.getP00());
  stroke.reshape(&(points[0]), points.size());
  stroke.setSelfLoop(true);
  return stroke;
}

//=============================================================================

// The system's clipboard, for the core and the tools.
class SystemClipboard final : public TClipboard {
public:
  const TClipboardData *data() const override {
    return clipboardData<TClipboardData>(QApplication::clipboard()->mimeData());
  }

  void setData(std::unique_ptr<TClipboardData> data) override {
    ClipboardMimeData *mime = new ClipboardMimeData(std::move(data));
    mime->setTransferFormats();
    QApplication::clipboard()->setMimeData(mime);
  }

  std::unique_ptr<StrokesData> transferredStrokes() const override {
    return ::transferredStrokes(QApplication::clipboard()->mimeData());
  }

  std::unique_ptr<RasterImageData> transferredDrawing() const override {
    return ::transferredDrawing(QApplication::clipboard()->mimeData());
  }

  TRasterP image() const override {
    const QImage image = QApplication::clipboard()->image();
    return image.height() > 0 ? TRasterP(rasterFromQImage(image)) : TRasterP();
  }
};

const bool clipboardIsInstalled = [] {
  TClipboard::install(new SystemClipboard());
  return true;
}();

}  // namespace

//=============================================================================
// ClipboardMimeData
//-----------------------------------------------------------------------------

ClipboardMimeData::ClipboardMimeData(std::unique_ptr<TClipboardData> data)
    : m_data(std::move(data)) {}

//-----------------------------------------------------------------------------

ClipboardMimeData::~ClipboardMimeData() {}

//-----------------------------------------------------------------------------

ClipboardMimeData *ClipboardMimeData::clone() const {
  ClipboardMimeData *copy = new ClipboardMimeData(
      std::unique_ptr<TClipboardData>(m_data ? m_data->clone() : nullptr));
  if (hasImage()) copy->setImageData(imageData());
  for (const QString &format : formats()) {
    if (format != "application/x-qt-image") copy->setData(format, data(format));
  }
  return copy;
}

//-----------------------------------------------------------------------------

void ClipboardMimeData::setTransferFormats() {
  if (auto strokes = dynamic_cast<const StrokesData *>(m_data.get()))
    setStrokesFormats(this, strokes->m_image);
  else if (auto drawing = dynamic_cast<const RasterImageData *>(m_data.get()))
    setDrawingFormats(this, *drawing);
}

//=============================================================================

std::unique_ptr<StrokesData> transferredStrokes(const QMimeData *mime) {
  if (!mime || !mime->hasFormat(VectorClipboardFormat)) return nullptr;
  const QByteArray bytes = vectorPliData(mime->data(VectorClipboardFormat));
  if (bytes.isEmpty()) return nullptr;
  QTemporaryDir dir;
  if (!dir.isValid()) return nullptr;
  QString path = dir.filePath("selection.pli");
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
    return nullptr;
  file.close();
  try {
    TLevelReaderP reader(TFilePath(path.toStdWString()));
    // PLI frame readers need loadInfo() to initialize the stream and palette.
    TLevelP level = reader->loadInfo();
    if (!level || level->getFrameCount() != 1) return nullptr;
    TImageReaderP frame = reader->getFrameReader(TFrameId(1));
    TImageP loaded      = frame ? frame->load() : TImageP();
    TVectorImageP image = loaded;
    if (!image || image->getStrokeCount() == 0 || !level->getPalette() ||
        level->getPalette()->getPageCount() == 0 ||
        level->getPalette()->getStyleCount() == 0)
      return nullptr;
    image->setPalette(level->getPalette());
    return std::unique_ptr<StrokesData>(new StrokesData(image.getPointer()));
  } catch (...) {
    return nullptr;
  }
}

//-----------------------------------------------------------------------------

std::unique_ptr<RasterImageData> transferredDrawing(const QMimeData *mime) {
  if (!mime || !mime->hasFormat(DrawingClipboardFormat)) return nullptr;
  QByteArray bytes = mime->data(DrawingClipboardFormat);
  if (bytes.isEmpty() || bytes.size() > 256 * 1024 * 1024) return nullptr;
  QDataStream stream(&bytes, QIODevice::ReadOnly);
  stream.setVersion(QDataStream::Qt_5_15);
  quint32 version;
  bool cm;
  double dpiX, dpiY, x0, y0, x1, y1, a11, a12, a13, a21, a22, a23;
  QByteArray paletteData;
  stream >> version >> cm >> dpiX >> dpiY >> x0 >> y0 >> x1 >> y1 >> a11 >>
      a12 >> a13 >> a21 >> a22 >> a23 >> paletteData;
  if (stream.status() != QDataStream::Ok || version != 1) return nullptr;
  TPaletteP palette =
      cm ? paletteFromBytes(paletteData) : TPaletteP(new TPalette);
  if (!palette) return nullptr;
  TRasterP raster;
  if (cm) {
    int width, height;
    QByteArray compressed;
    stream >> width >> height >> compressed;
    if (stream.status() != QDataStream::Ok || width <= 0 || height <= 0 ||
        width > 16384 || height > 16384 ||
        qint64(width) * height * 4 > 256 * 1024 * 1024)
      return nullptr;
    if (compressed.size() < 4) return nullptr;
    const auto *header =
        reinterpret_cast<const unsigned char *>(compressed.constData());
    const quint32 expandedSize = (quint32(header[0]) << 24) |
                                 (quint32(header[1]) << 16) |
                                 (quint32(header[2]) << 8) | header[3];
    if (expandedSize != qint64(width) * height * 4) return nullptr;
    QByteArray pixels = qUncompress(compressed);
    if (pixels.size() != qint64(width) * height * 4) return nullptr;
    QDataStream pixelStream(&pixels, QIODevice::ReadOnly);
    TRasterCM32P cmRaster(width, height);
    for (int y = 0; y < height; ++y)
      for (int x = 0; x < width; ++x) {
        quint32 value;
        pixelStream >> value;
        cmRaster->pixels(y)[x] = TPixelCM32(value);
      }
    raster = cmRaster;
  } else {
    QImage image;
    stream >> image;
    if (image.isNull() || image.width() > 16384 || image.height() > 16384 ||
        qint64(image.width()) * image.height() * 4 > 256 * 1024 * 1024)
      return nullptr;
    raster = rasterFromQImage(image.convertToFormat(QImage::Format_ARGB32));
  }
  if (stream.status() != QDataStream::Ok || !raster) return nullptr;
  TRectD bounds(x0, y0, x1, y1);
  if (bounds.isEmpty()) return nullptr;
  std::vector<TStroke> strokes(1, getStrokeByRect(bounds));
  std::vector<TRectD> rects;
  TAffine affine(a11, a12, a13, a21, a22, a23);
  std::unique_ptr<RasterImageData> result(
      cm ? static_cast<RasterImageData *>(new ToonzImageData)
         : static_cast<RasterImageData *>(new FullColorImageData));
  result->setData(raster, palette, dpiX, dpiY, raster->getSize(), rects,
                  strokes, strokes, affine);
  return result;
}
