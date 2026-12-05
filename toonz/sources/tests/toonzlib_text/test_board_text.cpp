// The text toonzlib writes into rendered pictures (step 18a of
// doc/nexttoonz_core_noqt.md, for 18b and 18c, which move it behind a text
// service): the clapperboard (BoardSettings::getBoardRaster, into rendered
// movies and board frames) and the scene and global frame numbers
// (TRasterImageUtils::addSceneNumbering, addGlobalNumbering).
//
// Which fonts a machine has, and how it draws them, change from machine to
// machine (and on macOS from day to day, KD-4), so a hash of pixels with
// text would not hold. Instead each picture is drawn twice, here: by the
// code under test and by a copy of the Qt code it ran before step 18,
// kept below, on the same inputs, in the same process; the two must be
// byte for byte the same. That holds on every machine and every day. The
// boards without text (image items on whole pixels, the white ground) are
// also pinned by a hash, the same on every platform.
//
// Qt's FreeType engine (Linux) draws a glyph the first time it meets it at a
// size a little differently from the times after (its glyph cache), so the
// reference draws each picture once before the comparison: both drawings
// compared are then the second or later.
//
// The date items (CurrentDate, CurrentDateTime) read the clock and the
// system's locale: left out here; 18c injects both and tests them.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "traster.h"
#include "trasterimage.h"
#include "tsystem.h"
#include "toutputproperties.h"
#include "toonz/boardsettings.h"
#include "toonz/sceneproperties.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/trasterimageutils.h"

#include <QColor>
#include <QDate>
#include <QFont>
#include <QFontMetrics>
#include <QFontMetricsF>
#include <QImage>
#include <QLocale>
#include <QPainter>
#include <QString>

#include <cstdio>
#include <memory>
#include <string>
#include <vector>

using nexttoonz_test::expectPinnedText;
using nexttoonz_test::fixturePath;

namespace {

//------------------------------------------------------------------------
//  The clapperboard as boardsettings.cpp drew it before step 18

struct RefItem {
  BoardItem::Type type;
  QRectF rect;
  int maximumFontSize;
  QColor color;
  QFont font;
  QString text;
  TFilePath imgPath;
  Qt::AspectRatioMode imgARMode;
};

// BoardItem's data, as the reference reads it (the one place that changes
// when BoardItem's types do)
RefItem toRef(BoardItem &item) {
  RefItem r;
  r.type            = item.getType();
  r.rect            = item.getRatioRect();
  r.maximumFontSize = item.getMaximumFontSize();
  r.color           = item.getColor();
  r.font            = item.font();
  r.text            = item.getFreeText();
  r.imgPath         = item.getImgPath();
  r.imgARMode       = item.getImgARMode();
  return r;
}

QString refContentText(const RefItem &it, ToonzScene *scene) {
  auto getDuration = [&]() {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int from, to, step;
    if (oprop->getRange(from, to, step))
      return to - from + 1;
    else
      return scene->getFrameCount();
  };
  switch (it.type) {
  case BoardItem::FreeText:
    return it.text;
  case BoardItem::ProjectName:
    return scene->getProject()->getName().getQString();
  case BoardItem::SceneName:
    return QString::fromStdWString(scene->getSceneName());
  case BoardItem::Duration_Frame:
    return QString::number(getDuration());
  case BoardItem::Duration_SecFrame: {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int fps                  = (int)oprop->getFrameRate();
    int frame                = getDuration();
    return QString("%1 + %2").arg(QString::number(frame / fps),
                                  QString::number(frame % fps));
  }
  case BoardItem::Duration_HHMMSSFF: {
    TOutputProperties *oprop = scene->getProperties()->getOutputProperties();
    int fps                  = (int)oprop->getFrameRate();
    int frame                = getDuration();
    int hh                   = frame / (fps * 60 * 60);
    frame -= hh * fps * 60 * 60;
    int mm = frame / (fps * 60);
    frame -= mm * fps * 60;
    int ss = frame / fps;
    int ff = frame % fps;
    return QString::number(hh).rightJustified(2, '0') + ":" +
           QString::number(mm).rightJustified(2, '0') + ":" +
           QString::number(ss).rightJustified(2, '0') + ":" +
           QString::number(ff).rightJustified(2, '0');
  }
  case BoardItem::UserName:
    return QString::fromStdWString(TSystem::getUserNameW());
  case BoardItem::ScenePath_Aliased:
    return scene->codeFilePath(scene->getScenePath()).getQString();
  case BoardItem::ScenePath_Full:
    return scene->decodeFilePath(scene->getScenePath()).getQString();
  case BoardItem::MoviePath_Aliased: {
    TFilePath fp = scene->getProperties()->getOutputProperties()->getPath();
    if (fp.getWideName() == L"")
      fp = fp.withName(scene->getScenePath().getName());
    return scene->codeFilePath(fp).getQString();
  }
  case BoardItem::MoviePath_Full: {
    TFilePath fp = scene->getProperties()->getOutputProperties()->getPath();
    if (fp.getWideName() == L"")
      fp = fp.withName(scene->getScenePath().getName());
    return scene->decodeFilePath(fp).getQString();
  }
  default:
    break;
  }
  return QString();
}

void refDrawItem(const RefItem &it, QPainter &p, QSize imgSize, int shrink,
                 ToonzScene *scene) {
  QSizeF imgSizeF(imgSize);
  QRectF itemRect(
      imgSizeF.width() * it.rect.left(), imgSizeF.height() * it.rect.top(),
      imgSizeF.width() * it.rect.width(), imgSizeF.height() * it.rect.height());

  if (it.type == BoardItem::Image) {
    if (it.imgPath.isEmpty()) return;
    TFilePath decodedPath = scene->decodeFilePath(it.imgPath);
    QImage img(decodedPath.getQString());
    if (it.imgARMode == Qt::KeepAspectRatio) {
      float ratio = std::min((float)itemRect.width() / (float)img.width(),
                             (float)itemRect.height() / (float)img.height());
      QSizeF imgSize((float)img.width() * ratio, (float)img.height() * ratio);
      QPointF imgTopLeft =
          itemRect.topLeft() +
          QPointF((itemRect.width() - imgSize.width()) * 0.5f,
                  (itemRect.height() - imgSize.height()) * 0.5f);
      p.drawImage(QRectF(imgTopLeft, imgSize), img);
    } else if (it.imgARMode == Qt::IgnoreAspectRatio)
      p.drawImage(itemRect, img);
    return;
  }

  QString contentText = refContentText(it, scene);

  QFont tmpFont(it.font);
  tmpFont.setPixelSize(100);
  QFontMetricsF tmpFm(tmpFont);
  QRectF tmpBounding =
      tmpFm.boundingRect(itemRect, Qt::AlignLeft | Qt::AlignTop, contentText);
  float ratio = std::min(itemRect.width() / tmpBounding.width(),
                         itemRect.height() / tmpBounding.height());
  int fontSize = (int)(100.0f * ratio);
  tmpFont.setPixelSize(fontSize);
  tmpFm = QFontMetricsF(tmpFont);
  tmpBounding =
      tmpFm.boundingRect(itemRect, Qt::AlignLeft | Qt::AlignTop, contentText);
  bool isInRect = itemRect.width() >= tmpBounding.width() &&
                  itemRect.height() >= tmpBounding.height();
  if (fontSize < it.maximumFontSize)
    while (1) {
      fontSize += (isInRect) ? 1 : -1;
      if (fontSize <= 0) return;
      tmpFont.setPixelSize(fontSize);
      tmpFm       = QFontMetricsF(tmpFont);
      tmpBounding = tmpFm.boundingRect(itemRect, Qt::AlignLeft | Qt::AlignTop,
                                       contentText);
      bool newIsInRect = (itemRect.width() >= tmpBounding.width() &&
                          itemRect.height() >= tmpBounding.height());
      if (isInRect != newIsInRect) {
        if (isInRect) fontSize--;
        break;
      }
    }
  fontSize = std::min(fontSize, it.maximumFontSize / shrink);
  QFont font(it.font);
  font.setPixelSize(fontSize);
  p.setFont(font);
  p.setPen(it.color);
  if (it.type == BoardItem::FreeText)
    p.drawText(itemRect, Qt::AlignLeft | Qt::AlignTop, contentText);
  else
    p.drawText(itemRect, Qt::AlignCenter, contentText);
}

TRaster32P refBoardRaster(BoardSettings &board, const TDimension &dim,
                          int shrink, ToonzScene *scene) {
  QImage img(dim.lx, dim.ly, QImage::Format_ARGB32);
  QPainter painter(&img);
  painter.fillRect(img.rect(), Qt::white);
  for (int i = board.getItemCount() - 1; i >= 0; i--)
    refDrawItem(toRef(board.getItem(i)), painter, img.rect().size(), shrink,
                scene);
  painter.end();
  TRaster32P boardRas(dim);
  int img_y = img.height() - 1;
  for (int j = 0; j < dim.ly; j++, img_y--) {
    TPixel32 *pix = boardRas->pixels(j);
    QRgb *img_p   = (QRgb *)img.scanLine(img_y);
    for (int i = 0; i < dim.lx; i++, pix++, img_p++) {
      pix->r = qRed(*img_p);
      pix->g = qGreen(*img_p);
      pix->b = qBlue(*img_p);
      pix->m = qAlpha(*img_p);
    }
  }
  return boardRas;
}

//------------------------------------------------------------------------
//  The frame numbers as trasterimageutils.cpp drew them before step 18

QImage refRasterToQImage(const TRasterP &ras) {
  return QImage(ras->getRawData(), ras->getLx(), ras->getLy(),
                QImage::Format_ARGB32_Premultiplied);
}

void refSceneNumbering(const TRasterP &raster, int globalIndex,
                       const std::wstring &sceneName, int sceneIndex) {
  int lx = raster->getLx(), ly = raster->getLy();
  QColor greyOverlay(100, 100, 100, 140);
  QImage image = refRasterToQImage(raster);
  QPainter p(&image);
  QFont numberingFont = QFont();
  numberingFont.setPixelSize(ly * 0.04);
  numberingFont.setBold(true);
  p.setFont(numberingFont);
  QTransform transform;
  p.setTransform(transform.translate(0, ly).scale(1, -1), true);
  QFontMetrics fm = p.fontMetrics();
  int fontHeight  = fm.height();
  int offset      = fontHeight * 0.2;
  QString sceneFrame = QString::number(sceneIndex);
  while (sceneFrame.size() < 4) sceneFrame.push_front("0");
  QString sceneNumberingString =
      QString::fromStdWString(sceneName) + ": " + sceneFrame;
  int sceneNumberingWidth = fm.horizontalAdvance(sceneNumberingString);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, 255));
  p.drawRect(offset, ly - offset - fontHeight, sceneNumberingWidth + offset * 2,
             fontHeight);
  p.setBrush(greyOverlay);
  p.drawRect(offset, ly - offset - fontHeight, sceneNumberingWidth + offset * 2,
             fontHeight);
  p.setPen(Qt::white);
  p.drawText(2 * offset, ly - 2 * offset, sceneNumberingString);
  QString globalFrame = QString::number(globalIndex);
  while (globalFrame.size() < 4) globalFrame.push_front("0");
  int gloablNumberingWidth = fm.horizontalAdvance(globalFrame);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, 255));
  p.drawRect(lx - 3 * offset - gloablNumberingWidth, ly - offset - fontHeight,
             gloablNumberingWidth + offset * 2, fontHeight);
  p.setBrush(greyOverlay);
  p.drawRect(lx - 3 * offset - gloablNumberingWidth, ly - offset - fontHeight,
             gloablNumberingWidth + offset * 2, fontHeight);
  p.setPen(Qt::white);
  p.drawText(lx - 2 * offset - gloablNumberingWidth, ly - 2 * offset,
             globalFrame);
  p.end();
}

void refGlobalNumbering(const TRasterP &raster, const std::wstring &sceneName,
                        int globalIndex) {
  int lx = raster->getLx(), ly = raster->getLy();
  (void)lx;
  QColor greyOverlay(100, 100, 100, 140);
  QImage image = refRasterToQImage(raster);
  QPainter p(&image);
  QFont numberingFont = QFont();
  numberingFont.setPixelSize(ly * 0.04);
  numberingFont.setBold(true);
  p.setFont(numberingFont);
  QTransform transform;
  p.setTransform(transform.translate(0, ly).scale(1, -1), true);
  QFontMetrics fm     = p.fontMetrics();
  int fontHeight      = fm.height();
  int offset          = fontHeight * 0.2;
  QString globalFrame = QString::number(globalIndex);
  while (globalFrame.size() < 4) globalFrame.push_front("0");
  QString globalNumberingString =
      QString::fromStdWString(sceneName) + ": " + globalFrame;
  int globalNumberingWidth = fm.horizontalAdvance(globalNumberingString);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(255, 255, 255, 255));
  p.drawRect(offset, ly - offset - fontHeight,
             globalNumberingWidth + offset * 2, fontHeight);
  p.setBrush(greyOverlay);
  p.drawRect(offset, ly - offset - fontHeight,
             globalNumberingWidth + offset * 2, fontHeight);
  p.setPen(Qt::white);
  p.drawText(2 * offset, ly - 2 * offset, globalNumberingString);
  p.end();
}

//------------------------------------------------------------------------

bool samePixels(const TRaster32P &a, const TRaster32P &b, std::string &where) {
  if (a->getSize() != b->getSize()) {
    where = "sizes differ";
    return false;
  }
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      if (a->pixels(y)[x] != b->pixels(y)[x]) {
        where = "first difference at " + std::to_string(x) + "," +
                std::to_string(y);
        return false;
      }
  return true;
}

std::string hashOf(const TRaster32P &ras) {
  unsigned long long h = 1469598103934665603ull;
  for (int y = 0; y < ras->getLy(); ++y) {
    const unsigned char *p =
        reinterpret_cast<const unsigned char *>(ras->pixels(y));
    for (int i = 0; i < ras->getLx() * 4; ++i)
      h = (h ^ p[i]) * 1099511628211ull;
  }
  char t[64];
  std::snprintf(t, sizeof t, "%dx%d %016llx", ras->getLx(), ras->getLy(), h);
  return t;
}

long changedPixels(const TRaster32P &a, const TRaster32P &b) {
  long n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) n += a->pixels(y)[x] != b->pixels(y)[x];
  return n;
}

std::unique_ptr<ToonzScene> loadScene(const std::string &name) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  scene->load(fixturePath("scenes/" + name + ".tnz"));
  return scene;
}

// A board with an item of every kind but the dates, in several rectangles,
// colours and fonts, an image kept in proportion and one stretched.
void fillBoard(BoardSettings &board) {
  const BoardItem::Type types[] = {
      BoardItem::FreeText,          BoardItem::ProjectName,
      BoardItem::SceneName,         BoardItem::Duration_Frame,
      BoardItem::Duration_SecFrame, BoardItem::Duration_HHMMSSFF,
      BoardItem::UserName,          BoardItem::ScenePath_Aliased,
      BoardItem::ScenePath_Full,    BoardItem::MoviePath_Aliased,
      BoardItem::MoviePath_Full,    BoardItem::Image,
      BoardItem::Image};
  const int n = int(sizeof(types) / sizeof(types[0]));
  for (int i = 1; i < n; ++i) board.addNewItem(board.getItemCount());
  for (int i = 0; i < n; ++i) {
    BoardItem &it = board.getItem(i);
    it.setType(types[i]);
    const double x = (i % 4) * 0.25, y = (i / 4) * 0.25;
    it.setRatioRect(QRectF(x + 0.01, y + 0.01, 0.23, 0.2 + 0.01 * (i % 3)));
    it.setColor(QColor(20 * i, 255 - 15 * i, 100, 255 - 5 * i));
    it.setMaximumFontSize(i % 2 ? 300 : 24);
    // a family named, so that the saved bytes are the same everywhere (the
    // default is the platform's); drawn with whatever the machine has
    it.font().setFamily("Helvetica");
    it.font().setBold(i % 3 == 1);
    it.font().setItalic(i % 3 == 2);
    if (types[i] == BoardItem::FreeText)
      it.setFreeText(QString::fromStdWString(
          L"Lorem ipsum\ndolor sit amet, été 日本"));
    if (types[i] == BoardItem::Image) {
      it.setImgPath(fixturePath("drawings/bg_gradient.0001.png"));
      it.setImgARMode(i == n - 1 ? Qt::IgnoreAspectRatio : Qt::KeepAspectRatio);
    }
  }
}

}  // namespace

// Every kind of item but the dates, at two sizes and two shrinks: the board
// is what the Qt code drew.
TEST(BoardText, IsWhatTheQtCodeDrew) {
  std::unique_ptr<ToonzScene> scene = loadScene("vector_basic");
  BoardSettings board;
  fillBoard(board);
  for (TDimension dim : {TDimension(320, 180), TDimension(1280, 720)})
    for (int shrink : {1, 2}) {
      refBoardRaster(board, dim, shrink, scene.get());  // the glyph cache
      TRaster32P ras = board.getBoardRaster(dim, shrink, scene.get());
      TRaster32P ref = refBoardRaster(board, dim, shrink, scene.get());
      std::string where;
      EXPECT_TRUE(samePixels(ras, ref, where))
          << dim.lx << "x" << dim.ly << " shrink " << shrink << ": " << where;
      // and something was drawn
      TRaster32P white(dim);
      white->fill(TPixel32::White);
      EXPECT_GT(changedPixels(ras, white), dim.lx * dim.ly / 20);
    }
}

// A board with no text (images on whole pixels): the same hash on every
// platform.
TEST(BoardText, WithoutTextIsPinned) {
  std::unique_ptr<ToonzScene> scene = loadScene("vector_basic");
  BoardSettings board;
  board.addNewItem(1);
  BoardItem &a = board.getItem(0);
  a.setType(BoardItem::Image);
  a.setRatioRect(QRectF(0.25, 0.25, 0.5, 0.5));
  a.setImgPath(fixturePath("drawings/bg_gradient.0001.png"));
  a.setImgARMode(Qt::IgnoreAspectRatio);
  BoardItem &b = board.getItem(1);
  b.setType(BoardItem::FreeText);
  b.setFreeText(QString());
  std::string s;
  for (TDimension dim : {TDimension(320, 180), TDimension(640, 360)}) {
    TRaster32P ras = board.getBoardRaster(dim, 1, scene.get());
    s += hashOf(ras) + "\n";
  }
  expectPinnedText("board", "withouttext", s);
}

// The scene and global frame numbers, over a picture and over transparent
// pixels, at three heights: what the Qt code drew.
TEST(BoardText, FrameNumbersAreWhatTheQtCodeDrew) {
  for (int ly : {180, 480, 1080})
    for (bool transparent : {false, true}) {
      TRaster32P base(ly * 16 / 9, ly);
      for (int y = 0; y < base->getLy(); ++y)
        for (int x = 0; x < base->getLx(); ++x)
          base->pixels(y)[x] =
              transparent ? TPixel32(0, 0, 0, 0)
                          : TPixel32((x * 7) & 255, (y * 5) & 255, 128, 255);
      const std::wstring name = L"scène_01";
      {
        TRaster32P got = base->clone(), ref = base->clone();
        refSceneNumbering(base->clone(), 1234, name, 56);  // the glyph cache
        TRasterImageUtils::addSceneNumbering(TRasterImageP(got), 1234, name,
                                             56);
        refSceneNumbering(ref, 1234, name, 56);
        std::string where;
        EXPECT_TRUE(samePixels(got, ref, where)) << "scene " << ly << where;
        EXPECT_GT(changedPixels(got, base), 50);
      }
      {
        TRaster32P got = base->clone(), ref = base->clone();
        refGlobalNumbering(base->clone(), name, 7);  // the glyph cache
        TRasterImageUtils::addGlobalNumbering(TRasterImageP(got), name, 7);
        refGlobalNumbering(ref, name, 7);
        std::string where;
        EXPECT_TRUE(samePixels(got, ref, where)) << "global " << ly << where;
        EXPECT_GT(changedPixels(got, base), 50);
      }
    }
}

// The board in the scene file: the bytes written, and read back, for every
// kind of item, with non-ASCII names, texts, suffix and font family. The
// second file pins what reading back does to the suffix and the font
// family: read byte by byte into QChars (tstream_qt.cpp), non-ASCII ones do
// not come back as they were.
TEST(BoardText, SavedBytes) {
  BoardSettings board;
  fillBoard(board);
  board.setActive(true);
  board.setDuration(12);
  board.setFileNameSuffix(QString::fromStdWString(L"board_é"));
  board.getItem(0).setName(QString::fromStdWString(L"näme"));
  board.getItem(1).font().setFamily(QString::fromStdWString(L"Fönt"));
  const TFilePath dir = nexttoonz_test::makeScratchDir("board_saved");
  {
    TOStream os(dir + "a.xml");
    os.openChild("clapperboardSettings");
    board.saveData(os);
    os.closeChild();
  }
  BoardSettings loaded;
  {
    TIStream is(dir + "a.xml");
    std::string tag;
    ASSERT_TRUE(is.matchTag(tag));
    loaded.loadData(is);
    is.closeChild();
  }
  {
    TOStream os(dir + "b.xml");
    os.openChild("clapperboardSettings");
    loaded.saveData(os);
    os.closeChild();
  }
  auto read = [](const TFilePath &fp) {
    FILE *f = std::fopen(::to_string(fp.getWideString()).c_str(), "rb");
    std::string s;
    char buf[4096];
    size_t n;
    while (f && (n = std::fread(buf, 1, sizeof buf, f)) > 0) s.append(buf, n);
    if (f) std::fclose(f);
    return s;
  };
  // the fixture's absolute path in it differs from machine to machine
  std::string a = read(dir + "a.xml");
  const std::string fixture =
      ::to_string(fixturePath("drawings").getWideString());
  for (size_t p; (p = a.find(fixture)) != std::string::npos;)
    a.replace(p, fixture.size(), "<fixture>");
  expectPinnedText("board", "saved", a);
  std::string b = read(dir + "b.xml");
  for (size_t p; (p = b.find(fixture)) != std::string::npos;)
    b.replace(p, fixture.size(), "<fixture>");
  expectPinnedText("board", "savedagain", b);
}
