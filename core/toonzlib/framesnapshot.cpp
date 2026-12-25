#include "toonz/framesnapshot.h"

// TnzLib includes
#include "toonz/stage.h"
#include "toonz/toonzscene.h"
#include "toonz/txsheet.h"
#include "toonz/txshsimplelevel.h"

// TnzCore includes
#include "timagecache.h"
#include "tpalette.h"
#include "tvectorimage.h"

using namespace Stage;

//*****************************************************************************************
//    Stage::FrameRecord  implementation
//*****************************************************************************************

void FrameRecord::addVectorImage(const TVectorImage *vi, const Player &player) {
  TPalette *palette = vi->getPalette();
  if (!palette) return;

  // An image that is there more than once is copied once
  TVectorImageP &copy = m_imageCopies[vi];
  if (!copy) {
    TPaletteP &paletteCopy = m_paletteCopies[palette];
    if (!paletteCopy) paletteCopy = palette->clone();
    copy = vi->clone();
    copy->setPalette(paletteCopy.getPointer());
  }

  Item item;
  item.m_kind         = Item::VectorImage;
  item.m_image        = copy;
  item.m_player       = player;
  item.m_player.m_sl  = 0;  // not to be looked at any more
  item.m_player.m_xsh = 0;
  m_items.push_back(item);
}

//-----------------------------------------------------------------------------

void FrameRecord::addRaster(const TRaster32P &ras, const TPoint &pos) {
  Item item;
  item.m_kind   = Item::Raster;
  item.m_raster = ras->clone();
  item.m_pos    = pos;
  m_items.push_back(item);
}

//-----------------------------------------------------------------------------

void FrameRecord::addMask(Item::Kind kind) {
  Item item;
  item.m_kind = kind;
  m_items.push_back(item);
}

//-----------------------------------------------------------------------------

void FrameRecord::finish() {
  m_imageCopies.clear();
  m_paletteCopies.clear();
}

//*****************************************************************************************
//    FrameSnapshot  implementation
//*****************************************************************************************

FrameSnapshot::FrameSnapshot(const ToonzScene &scene, const TDimension &size,
                             int row, const TXsheet *xsh)
    : m_size(size) {
  if (xsh == 0) xsh = scene.getXsheet();
  m_viewAff = ToonzScene::getFrameViewAff(size, row, xsh);

  struct Switches {  // put back even if an image cannot be loaded
    // temporarily disable "Visualize Vector As Raster" option to prevent
    // crash. (see the issue #2862)
    bool m_rasterizePli = TXshSimpleLevel::m_rasterizePli;
    bool m_cacheEnabled = TImageCache::instance()->isEnabled();
    Switches() {
      TImageCache::instance()->setEnabled(false);
      TXshSimpleLevel::m_rasterizePli = false;
    }
    ~Switches() {
      TXshSimpleLevel::m_rasterizePli = m_rasterizePli;
      TImageCache::instance()->setEnabled(m_cacheEnabled);
    }
  } switches;

  const ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
  RasterPainter painter(size, m_viewAff, TRect(size), vs, false);
  painter.setRecord(&m_record);
  Stage::visit(painter, const_cast<ToonzScene *>(&scene),
               const_cast<TXsheet *>(xsh), row);
  painter.flushRasterImages();
  m_record.finish();
}

//-----------------------------------------------------------------------------

void FrameSnapshot::draw(const TRaster32P &ras) const {
  assert(ras->getSize() == m_size);
  ToonzScene::drawFrame(
      ras, m_viewAff, ToonzScene::getFrameVisualSettings(), false,
      [this](RasterPainter &painter) { painter.replay(m_record); });
}
