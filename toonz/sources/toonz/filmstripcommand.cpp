

#include "filmstripcommand.h"

// Tnz6 includes
#include "tapp.h"
#include "tundo.h"
#include "historytypes.h"
#include "drawingdata.h"
#include "tinbetween.h"
#include "timagecache.h"

#include "tools/toolhandle.h"
#include "tools/toolutils.h"
#include "tools/rasterselection.h"

// TnzQt includes
#include "toonzqt/selection.h"
#include "toonzqt/dvdialog.h"
#include "toonzqt/clipboarddata.h"
#include "toonzqt/icongenerator.h"
#include "toonzqt/gutil.h"

// TnzLib includes
#include "toonz/palettecontroller.h"

#include "toonz/txshlevelhandle.h"
#include "toonz/txsheethandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/tpalettehandle.h"
#include "toonz/tframehandle.h"

#include "toonz/txshsimplelevel.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshsoundlevel.h"
#include "toonz/txshpalettelevel.h"
#include "toonz/txshpalettecolumn.h"
#include "toonz/txshsoundcolumn.h"

#include "toonz/tdrawingcmd.h"
#include "toonz/txsheet.h"
#include "toonz/txshcell.h"
#include "toonz/toonzscene.h"
#include "toonz/levelset.h"
#include "toonz/txshleveltypes.h"

#include "toonz/toonzimageutils.h"
#include "toonz/trasterimageutils.h"
#include "toonz/tcamera.h"
#include "toonz/preferences.h"

// TnzCore includes
#include "trop.h"

// Qt includes
#include <QApplication>
#include <QClipboard>
//=============================================================================
// The commands that need the interface: the clipboard, the areas that were
// copied from drawings. The rest is in the library (toonz/tdrawingcmd.h).
//-----------------------------------------------------------------------------

namespace {

void copyFramesWithoutUndo(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  QClipboard *clipboard = QApplication::clipboard();
  auto *data            = new DrawingData();
  data->setLevelFrames(sl, frames);
  clipboard->setMimeData(data, QClipboard::Clipboard);
}

//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// frames is a selected frames in the film strip
bool pasteAreasWithoutUndo(const TClipboardData *data, TXshSimpleLevel *sl,
                           std::set<TFrameId> &frames,
                           std::unique_ptr<TTileSet> &tileSet,
                           std::map<TFrameId, std::set<int>> &indices) {
  // paste between the same level must keep the palette unchanged
  // Not emitting PaletteChanged signal can avoid the update of color model
  bool paletteHasChanged = true;

  if (const auto *strokesData = dynamic_cast<const StrokesData *>(data)) {
    for (const TFrameId &fid : frames) {
      TImageP img = sl->getFrame(fid, true);
      if (!img) {
        img = sl->createEmptyFrame();
        sl->setFrame(fid, img);
      }
      TVectorImageP vi = img;
      TToonzImageP ti  = img;
      TRasterImageP ri = img;
      if (vi) {
        std::set<int> imageIndices;
        strokesData->getImage(vi, imageIndices, true);
        indices[fid] = imageIndices;
      } else if (ti) {
        std::unique_ptr<ToonzImageData> toonzImageData(
            strokesData->toToonzImageData(ti));
        return pasteAreasWithoutUndo(toonzImageData.get(), sl, frames, tileSet,
                                     indices);
      } else if (ri) {
        double dpix, dpiy;
        ri->getDpi(dpix, dpiy);
        if (dpix == 0 || dpiy == 0) {
          TPointD dpi = sl->getScene()->getCurrentCamera()->getDpi();
          dpix        = dpi.x;
          dpiy        = dpi.y;
          ri->setDpi(dpix, dpiy);
        }
        std::unique_ptr<FullColorImageData> fullColorImageData(
            strokesData->toFullColorImageData(ri));
        return pasteAreasWithoutUndo(fullColorImageData.get(), sl, frames,
                                     tileSet, indices);
      }
    }
  } else if (const auto *rasterImageData =
                 dynamic_cast<const RasterImageData *>(data)) {
    for (const TFrameId &fid : frames) {
      if ((sl->getType() == PLI_XSHLEVEL || sl->getType() == TZP_XSHLEVEL) &&
          dynamic_cast<const FullColorImageData *>(rasterImageData)) {
        DVGui::error(QObject::tr(
            "The copied selection cannot be pasted in the current drawing."));
        return false;
      }
      TImageP img = sl->getFrame(fid, true);
      if (!img) {
        img = sl->createEmptyFrame();
        sl->setFrame(fid, img);
      }
      TToonzImageP ti  = img;
      TRasterImageP ri = img;
      TVectorImageP vi = img;
      if (ti) {
        TRasterP ras;
        double dpiX, dpiY;
        std::vector<TRectD> rects;
        std::vector<TStroke> strokes, originalStrokes;
        TAffine affine;
        int styleCountBeforePasteImage = ti->getPalette()->getStyleCount();

        rasterImageData->getData(ras, dpiX, dpiY, rects, strokes,
                                 originalStrokes, affine, ti->getPalette());

        if (styleCountBeforePasteImage == ti->getPalette()->getStyleCount())
          paletteHasChanged = false;

        double imgDpiX, imgDpiY;
        ti->getDpi(imgDpiX, imgDpiY);
        TScale sc(imgDpiX / dpiX, imgDpiY / dpiY);
        affine *= sc;

        TRectD boxD;
        if (!rects.empty()) boxD = rects[0];
        if (!strokes.empty()) boxD = strokes[0].getBBox();
        for (const auto &r : rects) boxD += r;
        for (const auto &s : strokes) boxD += s.getBBox();
        boxD       = affine * boxD;
        TRect box  = ToonzImageUtils::convertWorldToRaster(boxD, ti);
        TPoint pos = box.getP00();

        if (pos.x < 0) pos.x = 0;
        if (pos.y < 0) pos.y = 0;

        if (!tileSet)
          tileSet = std::make_unique<TTileSetCM32>(ti->getRaster()->getSize());
        if (box.overlaps(ti->getRaster()->getBounds()))
          tileSet->add(ti->getRaster(), box);
        else
          tileSet->add(nullptr);
        TRasterCM32P app = ras;
        if (app) {
          TRop::over(ti->getRaster(), app, pos, affine);
          ToolUtils::updateSaveBox(sl, fid);
        }
      } else if (ri) {
        TRasterP ras;
        double dpiX = 0, dpiY = 0, imgDpiX = 0, imgDpiY = 0;
        std::vector<TRectD> rects;
        std::vector<TStroke> strokes, originalStrokes;
        TAffine affine;

        ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
        if (!scene) return false;
        TCamera *camera   = scene->getCurrentCamera();
        TPointD cameraDpi = camera->getDpi();
        if (cameraDpi.x == 0.0 || cameraDpi.y == 0.0) return false;

        rasterImageData->getData(ras, dpiX, dpiY, rects, strokes,
                                 originalStrokes, affine, ri->getPalette());
        if (dpiX == 0 || dpiY == 0) {
          dpiX = cameraDpi.x;
          dpiY = cameraDpi.y;
        }
        ri->getDpi(imgDpiX, imgDpiY);
        if (imgDpiX == 0 || imgDpiY == 0) {
          imgDpiX = cameraDpi.x;
          imgDpiY = cameraDpi.y;
        }
        TScale sc(imgDpiX / dpiX, imgDpiY / dpiY);
        affine *= sc;

        TRectD boxD;
        if (!rects.empty()) boxD = rects[0];
        if (!strokes.empty()) boxD = strokes[0].getBBox();
        for (const auto &r : rects) boxD += r;
        for (const auto &s : strokes) boxD += s.getBBox();
        boxD       = affine * boxD;
        TRect box  = TRasterImageUtils::convertWorldToRaster(boxD, ri);
        TPoint pos = box.getP00();

        if (!tileSet)
          tileSet =
              std::make_unique<TTileSetFullColor>(ri->getRaster()->getSize());
        if (box.overlaps(ri->getRaster()->getBounds()))
          tileSet->add(ri->getRaster(), box);
        else
          tileSet->add(nullptr);

        TRasterCM32P app = ras;
        if (app)
          TRop::over(ri->getRaster(), app, ri->getPalette(), pos, affine);
        else
          TRop::over(ri->getRaster(), ras, pos, affine);
      } else if (vi) {
        std::unique_ptr<StrokesData> strokesData(
            rasterImageData->toStrokesData(sl->getScene()));
        return pasteAreasWithoutUndo(strokesData.get(), sl, frames, tileSet,
                                     indices);
      }
    }
  } else
    return false;

  if (paletteHasChanged)
    TApp::instance()
        ->getPaletteController()
        ->getCurrentLevelPalette()
        ->notifyPaletteChanged();

  invalidateIcons(sl, frames);
  sl->setDirtyFlag(true);
  TApp::instance()->getCurrentLevel()->notifyLevelChange();

  return true;
}

//-----------------------------------------------------------------------------

void removeFramesWithoutUndo(const TXshSimpleLevelP &sl,
                             const std::set<TFrameId> &frames) {
  TDrawingCmd::removeFramesWithoutUndo(sl.getPointer(), frames,
                                       TApp::instance()->getXsheetCmdContext());
}

//-----------------------------------------------------------------------------

// The level's frames of the clipboard; null: something else is there.
const DrawingData *copiedFrames() {
  return dynamic_cast<const DrawingData *>(
      QApplication::clipboard()->mimeData());
}

//-----------------------------------------------------------------------------

void pasteCopiedFrames(TXshSimpleLevel *sl, std::set<TFrameId> &frames,
                       TDrawingCmd::PasteMode mode) {
  if (!sl || sl->isReadOnly() || sl->isSubsequence()) return;
  const DrawingData *clipboardData = copiedFrames();
  if (!clipboardData) return;
  // (the question may change the clipboard)
  const DrawingData data(clipboardData);

  if ((frames.empty() && mode != TDrawingCmd::PasteMode::SameNumber) ||
      !data.canGetLevelFrames(sl, frames,
                              mode == TDrawingCmd::PasteMode::SameNumber
                                  ? DrawingData::OVER_FRAMEID
                                  : DrawingData::OVER_SELECTION))
    return;
  bool keepOriginalPalette = true;
  if (!data.askWhichPalette(sl, keepOriginalPalette)) return;
  TDrawingCmd::pasteFrames(sl, frames, data, mode, keepOriginalPalette,
                           TApp::instance()->getXsheetCmdContext());
}

// PasteRasterAreasUndo
//-----------------------------------------------------------------------------

class PasteRasterAreasUndo final : public TUndo {
  TXshSimpleLevelP m_level;
  std::set<TFrameId> m_frames;
  std::unique_ptr<TTileSet> m_tiles;
  std::unique_ptr<RasterImageData> m_data;
  TPaletteP m_oldPalette;
  TPaletteP m_newPalette;
  bool m_isFrameInserted;

public:
  PasteRasterAreasUndo(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                       TTileSet *tiles, const RasterImageData *data,
                       TPalette *plt, bool isFrameInserted)
      : m_level(sl)
      , m_frames(frames)
      , m_tiles(tiles)
      , m_data(data->clone())
      , m_oldPalette(plt->clone())
      , m_isFrameInserted(isFrameInserted) {
    assert(m_tiles->getTileCount() == m_frames.size());
  }

  void onAdd() override { m_newPalette = m_level->getPalette()->clone(); }

  void undo() const override {
    if (!m_level || m_frames.empty()) return;
    std::set<TFrameId> frames = m_frames;

    if (m_isFrameInserted) {
      removeFramesWithoutUndo(m_level, frames);
    } else {
      int i = 0;
      const TTileSetCM32 *tileSetCM =
          dynamic_cast<const TTileSetCM32 *>(m_tiles.get());
      const TTileSetFullColor *tileSetFC =
          dynamic_cast<const TTileSetFullColor *>(m_tiles.get());
      for (const TFrameId &fid : m_frames) {
        TImageP image = m_level->getFrame(fid, true);
        if (!image) continue;
        TRasterImageP ri(image);
        TToonzImageP ti(image);
        if (tileSetCM) {
          const TTileSetCM32::Tile *tile = tileSetCM->getTile(i);
          if (!tile) {
            ++i;
            continue;
          }
          TRasterCM32P tileRas;
          tile->getRaster(tileRas);
          assert(ti);
          ti->getRaster()->copy(tileRas, tile->m_rasterBounds.getP00());
          ToolUtils::updateSaveBox(m_level, fid);
        } else if (tileSetFC) {
          const TTileSetFullColor::Tile *tile = tileSetFC->getTile(i);
          if (!tile) {
            ++i;
            continue;
          }
          TRasterP tileRas;
          tile->getRaster(tileRas);
          assert(ri);
          ri->getRaster()->copy(tileRas, tile->m_rasterBounds.getP00());
        }
        ++i;
      }
    }

    if (m_oldPalette) {
      m_level->getPalette()->assign(m_oldPalette->clone());
      TApp::instance()
          ->getPaletteController()
          ->getCurrentLevelPalette()
          ->notifyPaletteChanged();
    }

    invalidateIcons(m_level.getPointer(), m_frames);
    TApp::instance()->getCurrentLevel()->notifyLevelChange();
  }

  void redo() const override {
    if (!m_level || m_frames.empty()) return;
    if (m_isFrameInserted) {
      assert(m_frames.size() == 1);
      TImageP img = m_level->createEmptyFrame();
      m_level->setFrame(*m_frames.begin(), img);
    }

    for (const TFrameId &fid : m_frames) {
      TImageP image    = m_level->getFrame(fid, true);
      TRasterImageP ri = image;
      TToonzImageP ti  = image;
      if (ti) {
        TRasterP ras;
        double dpiX, dpiY;
        std::vector<TRectD> rects;
        std::vector<TStroke> strokes, originalStrokes;
        TAffine affine;
        m_data->getData(ras, dpiX, dpiY, rects, strokes, originalStrokes,
                        affine, ti->getPalette());
        double imgDpiX, imgDpiY;
        ti->getDpi(imgDpiX, imgDpiY);
        TScale sc(imgDpiX / dpiX, imgDpiY / dpiY);
        affine *= sc;

        TRectD boxD;
        if (!rects.empty()) boxD = rects[0];
        if (!strokes.empty()) boxD = strokes[0].getBBox();
        for (const auto &r : rects) boxD += r;
        for (const auto &s : strokes) boxD += s.getBBox();
        boxD       = affine * boxD;
        TRect box  = ToonzImageUtils::convertWorldToRaster(boxD, ti);
        TPoint pos = box.getP00();

        TRasterCM32P app = ras;
        TRop::over(ti->getRaster(), app, pos, affine);
        ToolUtils::updateSaveBox(m_level, fid);
      } else if (ri) {
        TRasterP ras;
        double dpiX, dpiY;
        std::vector<TRectD> rects;
        std::vector<TStroke> strokes, originalStrokes;
        TAffine affine;
        m_data->getData(ras, dpiX, dpiY, rects, strokes, originalStrokes,
                        affine, ri->getPalette());
        double imgDpiX, imgDpiY;
        if (dpiX == 0 && dpiY == 0) {
          ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
          if (scene) {
            TCamera *camera = scene->getCurrentCamera();
            TPointD dpi     = camera->getDpi();
            dpiX            = dpi.x;
            dpiY            = dpi.y;
          } else
            return;
        }
        ri->getDpi(imgDpiX, imgDpiY);
        TScale sc(imgDpiX / dpiX, imgDpiY / dpiY);
        affine *= sc;

        TRectD boxD;
        if (!rects.empty()) boxD = rects[0];
        if (!strokes.empty()) boxD = strokes[0].getBBox();
        for (const auto &r : rects) boxD += r;
        for (const auto &s : strokes) boxD += s.getBBox();
        boxD       = affine * boxD;
        TRect box  = TRasterImageUtils::convertWorldToRaster(boxD, ri);
        TPoint pos = box.getP00();

        TRasterCM32P app = ras;
        if (app)
          TRop::over(ri->getRaster(), app, ri->getPalette(), pos, affine);
        else
          TRop::over(ri->getRaster(), ras, pos, affine);
      }
    }

    if (m_newPalette) {
      m_level->getPalette()->assign(m_newPalette->clone());
      TApp::instance()
          ->getPaletteController()
          ->getCurrentLevelPalette()
          ->notifyPaletteChanged();
    }

    invalidateIcons(m_level.getPointer(), m_frames);
    TApp::instance()->getCurrentLevel()->notifyLevelChange();
  }

  int getSize() const override {
    return sizeof(*this) + sizeof(*m_data) + sizeof(*m_tiles);
  }

  std::wstring getHistoryString() override {
    QString str = QObject::tr("Paste  : Level %1 : Frame ")
                      .arg(QString::fromStdWString(m_level->getName()));
    bool first = true;
    for (const TFrameId &fid : m_frames) {
      if (!first) str += QString(", ");
      first = false;
      str += QString::number(fid.getNumber());
    }
    return (str).toStdWString();
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }

private:
  Q_DISABLE_COPY_MOVE(PasteRasterAreasUndo);
};

//=============================================================================
// PasteVectorAreasUndo
//-----------------------------------------------------------------------------

class PasteVectorAreasUndo final : public TUndo {
  TXshSimpleLevelP m_level;
  std::set<TFrameId> m_frames;
  std::map<TFrameId, std::set<int>> m_indices;
  std::unique_ptr<StrokesData> m_data;
  TPaletteP m_oldPalette;
  TPaletteP m_newPalette;
  bool m_isFrameInserted;

public:
  PasteVectorAreasUndo(TXshSimpleLevel *sl, const std::set<TFrameId> &frames,
                       std::map<TFrameId, std::set<int>> &indices,
                       const StrokesData *data, TPalette *plt,
                       bool isFrameInserted)
      : m_level(sl)
      , m_frames(frames)
      , m_indices(indices)
      , m_data(data->clone())
      , m_oldPalette(plt->clone())
      , m_isFrameInserted(isFrameInserted) {}

  void onAdd() override { m_newPalette = m_level->getPalette()->clone(); }

  void undo() const override {
    if (!m_level || m_frames.empty()) return;

    if (m_isFrameInserted) {
      removeFramesWithoutUndo(m_level, m_frames);
    } else {
      for (const TFrameId &fid : m_frames) {
        TVectorImageP img = m_level->getFrame(fid, true);
        if (!img) continue;
        auto it = m_indices.find(fid);
        if (it == m_indices.end()) continue;
        const std::set<int> &imageIndices = it->second;
        // remove strokes in reverse order
        for (auto it2 = imageIndices.rbegin(); it2 != imageIndices.rend();
             ++it2)
          img->removeStroke(*it2);
      }
    }

    if (m_oldPalette) {
      m_level->getPalette()->assign(m_oldPalette->clone());
      TApp::instance()
          ->getPaletteController()
          ->getCurrentLevelPalette()
          ->notifyPaletteChanged();
    }

    invalidateIcons(m_level.getPointer(), m_frames);
    TApp::instance()->getCurrentLevel()->notifyLevelChange();
  }

  void redo() const override {
    if (!m_level || m_frames.empty()) return;

    if (m_isFrameInserted) {
      assert(m_frames.size() == 1);
      TVectorImageP img = m_level->createEmptyFrame();
      m_level->setFrame(*m_frames.begin(), img);
    }

    for (const TFrameId &fid : m_frames) {
      TVectorImageP img = m_level->getFrame(fid, true);
      assert(img);
      if (!img) continue;
      std::set<int> app;
      m_data->getImage(img, app, true);
    }

    if (m_newPalette) {
      m_level->getPalette()->assign(m_newPalette->clone());
      TApp::instance()
          ->getPaletteController()
          ->getCurrentLevelPalette()
          ->notifyPaletteChanged();
    }

    invalidateIcons(m_level.getPointer(), m_frames);
    TApp::instance()->getCurrentLevel()->notifyLevelChange();
  }

  int getSize() const override { return sizeof(*this) + sizeof(*m_data); }

  std::wstring getHistoryString() override {
    QString str = QObject::tr("Paste  : Level %1 : Frame ")
                      .arg(QString::fromStdWString(m_level->getName()));
    bool first = true;
    for (const TFrameId &fid : m_frames) {
      if (!first) str += QString(", ");
      first = false;
      str += QString::number(fid.getNumber());
    }
    return (str).toStdWString();
  }
  int getHistoryType() override { return HistoryType::FilmStrip; }

private:
  Q_DISABLE_COPY_MOVE(PasteVectorAreasUndo);
};

//=============================================================================
}  // namespace

//=============================================================================
// copy
//-----------------------------------------------------------------------------

void FilmstripCmd::copy(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  if (!sl || frames.empty()) return;
  copyFramesWithoutUndo(sl, frames);
}

//=============================================================================
// paste
//-----------------------------------------------------------------------------

void FilmstripCmd::paste(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  if (!sl || sl->isReadOnly() || frames.empty()) return;

  if (copiedFrames()) {
    pasteCopiedFrames(sl, frames, TDrawingCmd::PasteMode::Insert);
    return;
  }

  QClipboard *clipboard = QApplication::clipboard();
  std::unique_ptr<QMimeData> data(cloneData(clipboard->mimeData()));

  bool isFrameToInsert =
      (frames.size() == 1) ? !sl->isFid(*frames.begin()) : false;
  std::unique_ptr<TTileSet> tileSet;
  std::map<TFrameId, std::set<int>> indices;
  std::unique_ptr<TUndo> undo;
  TPaletteP plt    = sl->getPalette()->clone();
  QImage clipImage = clipboard->image();

  const auto *fullColorData = clipboardData<FullColorImageData>(data.get());

  if ((!clipImage.isNull() || fullColorData) && sl->getType() != OVL_XSHLEVEL) {
    DVGui::error(QObject::tr(
        "Can't paste full raster data on a non full raster level."));
    return;
  }

  if (sl->getType() == OVL_XSHLEVEL && !clipImage.isNull()) {
    if (sl->getResolution().lx < clipImage.width() ||
        sl->getResolution().ly < clipImage.height()) {
      clipImage = clipImage.scaled(sl->getResolution().lx,
                                   sl->getResolution().ly, Qt::KeepAspectRatio);
    }

    std::vector<TRectD> rects;
    const std::vector<TStroke> strokes, originalStrokes;
    TAffine aff;
    TRasterP ras = rasterFromQImage(clipImage);
    rects.emplace_back(0.0 - clipImage.width() / 2,
                       0.0 - clipImage.height() / 2, clipImage.width() / 2,
                       clipImage.height() / 2);
    std::unique_ptr<FullColorImageData> qimageData(new FullColorImageData());
    TDimension dim   = sl->getResolution();
    qimageData->setData(ras, plt, 120.0, 120.0, dim, rects, strokes,
                        originalStrokes, aff);
    data.reset(new ClipboardMimeData(std::move(qimageData)));
  }

  if (sl && sl->getType() == OVL_XSHLEVEL) {
    ToolHandle *toolHandle = TApp::instance()->getCurrentTool();
    if (toolHandle->getTool()->getName() == "T_Selection") {
      TSelection *ts = toolHandle->getTool()->getSelection();
      if (auto *rs = dynamic_cast<RasterSelection *>(ts)) {
        toolHandle->getTool()->onDeactivate();
        toolHandle->getTool()->onActivate();
        rs->pasteSelection();
        return;
      }
    }
  }

  bool isPaste = pasteAreasWithoutUndo(
      clipboardData<TClipboardData>(data.get()), sl, frames, tileSet, indices);
  if (!isPaste) return;

  if (const auto *rasterImageData =
          clipboardData<RasterImageData>(data.get())) {
    if (tileSet) {
      undo = std::make_unique<PasteRasterAreasUndo>(
          sl, frames, tileSet.release(), rasterImageData, plt.getPointer(),
          isFrameToInsert);
    }
    if (!indices.empty()) {
      undo = std::make_unique<PasteVectorAreasUndo>(
          sl, frames, indices, rasterImageData->toStrokesData(sl->getScene()),
          plt.getPointer(), isFrameToInsert);
    }
  } else if (const auto *strokesData = clipboardData<StrokesData>(data.get())) {
    if (tileSet) {
      TImageP img      = sl->getFrame(*frames.begin(), false);
      TRasterImageP ri = img;
      TToonzImageP ti  = img;
      if (ti) {
        undo = std::make_unique<PasteRasterAreasUndo>(
            sl, frames, tileSet.release(), strokesData->toToonzImageData(ti),
            plt.getPointer(), isFrameToInsert);
      } else if (ri) {
        double dpix, dpiy;
        ri->getDpi(dpix, dpiy);
        if (dpix == 0 || dpiy == 0) {
          TPointD dpi = sl->getScene()->getCurrentCamera()->getDpi();
          dpix        = dpi.x;
          dpiy        = dpi.y;
          ri->setDpi(dpix, dpiy);
        }
        undo = std::make_unique<PasteRasterAreasUndo>(
            sl, frames, tileSet.release(),
            strokesData->toFullColorImageData(ri), plt.getPointer(),
            isFrameToInsert);
      }
    } else if (!indices.empty()) {
      undo = std::make_unique<PasteVectorAreasUndo>(
          sl, frames, indices, strokesData, plt.getPointer(), isFrameToInsert);
    }
  }

  if (undo) {
    TUndoManager::manager()->add(undo.release());
  }
}

//=============================================================================
// merge, pasteInto
//-----------------------------------------------------------------------------

void FilmstripCmd::merge(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  pasteCopiedFrames(sl, frames, TDrawingCmd::PasteMode::SameNumber);
}

//-----------------------------------------------------------------------------

void FilmstripCmd::pasteInto(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  pasteCopiedFrames(sl, frames, TDrawingCmd::PasteMode::Replace);
}

//=============================================================================
// cut
//-----------------------------------------------------------------------------

void FilmstripCmd::cut(TXshSimpleLevel *sl, std::set<TFrameId> &frames) {
  std::unique_ptr<DrawingDataCore> data = TDrawingCmd::cutFrames(
      sl, frames, TApp::instance()->getXsheetCmdContext());
  if (data)
    QApplication::clipboard()->setMimeData(new DrawingData(data.get()),
                                           QClipboard::Clipboard);
}
