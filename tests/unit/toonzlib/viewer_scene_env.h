#pragma once

#ifndef VIEWER_SCENE_ENV_H
#define VIEWER_SCENE_ENV_H

// For the tests of what a viewer keeps of its picture: a scene of every kind
// of column, and something done to it, at random.

#include "toonzlib_test_env.h"

#include "tcanvasutil.h"
#include "tdoublekeyframe.h"
#include "tdoubleparam.h"
#include "tpalette.h"
#include "tparallel.h"
#include "tpixelutils.h"
#include "trasterimage.h"
#include "trop.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorrasterizer.h"
#include "toonz/levelproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/viewer/viewerpicture.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <random>
#include <string>

const int kWidth = 400, kHeight = 260;  // of every raster

class SceneAtRandom {
public:
  std::mt19937 m_random;
  std::unique_ptr<ToonzScene> &m_scene;
  ViewerPicture::Options &m_options;
  std::vector<TXshSimpleLevel *> m_levels;
  int m_column = 0;  // the one that is worked on
  int m_row    = 0;  // the one that is looked at

  SceneAtRandom(std::unique_ptr<ToonzScene> &scene,
                ViewerPicture::Options &options)
      : m_scene(scene), m_options(options) {}

  double real(double from, double to) {
    return from + (to - from) * (m_random() / 4294967296.0);
  }
  int whole(int below) { return int(m_random() % below); }
  TPixel32 colour() {
    return TPixel32(whole(256), whole(256), whole(256),
                    whole(3) ? 255 : whole(256));
  }
  TPixel32 again() {
    const TPixel32 some[] = {TPixel32(200, 30, 40), TPixel32(20, 90, 220, 120),
                             TPixel32(40, 180, 60)};
    return some[whole(3)];
  }

  TStroke *stroke() {
    const TPointD at(real(-180, 180), real(-120, 120));
    std::vector<TThickPoint> points;
    for (int i = 0; i < 5; ++i)
      points.push_back(TThickPoint(at + TPointD(real(-30, 30), real(-30, 30)),
                                   real(0.5, 6)));
    TStroke *stroke = new TStroke(points);
    stroke->setStyle(1 + whole(3));
    return stroke;
  }

  void addColumn(int type) {
    TXsheet *xsh = m_scene->getXsheet();
    const TDimension size(kWidth, kHeight);
    // (a name that is there already is not one it finds its way out of)
    const std::wstring name(1, wchar_t(L'a' + m_levels.size()));
    TXshSimpleLevel *sl =
        m_scene->createNewLevel(type, L"level_" + name, size, 160.0 / 3)
            ->getSimpleLevel();
    TImageP image;
    if (type == PLI_XSHLEVEL) {
      TVectorImageP vi(new TVectorImage);
      for (int i = 0; i < 12; ++i) vi->addStroke(stroke());
      image = vi;
    } else if (type == TZP_XSHLEVEL) {
      TRasterCM32P ras(size);
      ras->fill(TPixelCM32(0, 0, 255));
      image = new TToonzImage(ras, ras->getBounds());
    } else {
      TRaster32P ras(size);
      ras->clear();
      image = new TRasterImage(ras);
    }
    if (TPalette *palette = sl->getPalette()) {
      while (palette->getStyleCount() < 4) palette->addStyle(colour());
      image->setPalette(palette);
    }
    if (const TToonzImageP ti = image) ti->setDpi(160.0 / 3, 160.0 / 3);
    if (const TRasterImageP ri = image) ri->setDpi(160.0 / 3, 160.0 / 3);
    sl->setFrame(TFrameId(1), image);
    const int column = xsh->getColumnCount();
    xsh->setCell(0, column, TXshCell(sl, TFrameId(1)));
    m_levels.push_back(sl);
    for (int i = 0; i < 6; ++i) paint(int(m_levels.size()) - 1);
  }

  // The drawing of the level that is seen in its column now
  TFrameId shownIn(int column) const {
    const TXshCell &cell = m_scene->getXsheet()->getCell(m_row, column);
    return cell.isEmpty() ? TFrameId(1) : cell.getFrameId();
  }

  // A patch of the image, whose rectangle in the scene is returned.
  TRectD paint(int column) {
    const TImageP image = m_levels[column]->getFrame(shownIn(column), true);
    if (const TVectorImageP vi = image) {
      if (whole(2) && vi->getStrokeCount() > 4) {
        TStroke *s        = vi->getStroke(whole(vi->getStrokeCount()));
        const TRectD from = s->getBBox();
        s->transform(TTranslation(real(-15, 15), real(-15, 15)));
        s->invalidate();
        return from + s->getBBox();
      }
      if (whole(3) == 0 && vi->getStrokeCount() > 4) {
        const int i     = whole(vi->getStrokeCount());
        const TRectD at = vi->getStroke(i)->getBBox();
        vi->deleteStroke(i);
        return at;
      }
      TStroke *s = stroke();
      vi->addStroke(s);
      return s->getBBox();
    }
    const int w = 1 + whole(whole(4) ? 40 : 300), h = 1 + whole(60);
    const int x = whole(kWidth - w + 1), y = whole(kHeight - h + 1);
    if (const TToonzImageP ti = image) {
      const TRasterCM32P ras = ti->getRaster();
      const TPixelCM32 pixel(whole(4), whole(4), whole(3) * 127);
      for (int i = y; i < y + h; ++i)
        for (int j = x; j < x + w; ++j) ras->pixels(i)[j] = pixel;
    } else {
      const TRaster32P ras = TRasterImageP(image)->getRaster();
      const TPixel32 pixel = premultiply(colour());
      for (int i = y; i < y + h; ++i)
        for (int j = x; j < x + w; ++j) ras->pixels(i)[j] = pixel;
    }
    return TRectD(x, y, x + w, y + h) - TPointD(0.5 * kWidth, 0.5 * kHeight);
  }

  TAffine placement(int column) {
    return m_scene->getXsheet()->getPlacement(TStageObjectId::ColumnId(column),
                                              m_row);
  }

  // Of the scene that is there, all other columns; and a view of it.
  void make() {
    TXsheet *xsh = m_scene->getXsheet();
    while (xsh->getColumnCount() > 0) xsh->removeColumn(0);
    const int types[] = {OVL_XSHLEVEL, OVL_XSHLEVEL, TZP_XSHLEVEL, PLI_XSHLEVEL,
                         TZP_XSHLEVEL, OVL_XSHLEVEL, PLI_XSHLEVEL};
    for (int type : types) addColumn(type);
    std::shuffle(m_levels.begin(), m_levels.end(), m_random);
    for (int i = 0; i < (int)m_levels.size(); ++i)
      xsh->setCell(0, i, TXshCell(m_levels[i], TFrameId(1)));
    // two levels with one palette
    for (int type : {PLI_XSHLEVEL, TZP_XSHLEVEL}) {
      TPalette *palette = nullptr;
      for (TXshSimpleLevel *sl : m_levels) {
        if (sl->getType() != type && whole(3)) continue;
        if (!palette)
          palette = sl->getPalette();
        else if (sl->getPalette() && whole(2)) {
          sl->setPalette(palette);
          sl->getFrame(TFrameId(1), true)->setPalette(palette);
        }
      }
    }
    // and a level that is in a sub-xsheet too
    if (whole(2)) {
      TXshChildLevel *child =
          m_scene->createNewLevel(CHILD_XSHLEVEL)->getChildLevel();
      child->getXsheet()->setCell(
          0, 0, TXshCell(m_levels[whole(m_levels.size())], TFrameId(1)));
      child->getXsheet()->updateFrameCount();
      const int last = xsh->getColumnCount();
      xsh->setCell(0, last, TXshCell(child, TFrameId(1)));
      xsh->getStageObject(TStageObjectId::ColumnId(last))
          ->getParam(TStageObject::T_X)
          ->setDefaultValue(0.7);
    }
    xsh->updateFrameCount();

    m_options.view = TScale(real(0.4, 2.5)) * TRotation(whole(2) * real(0, 90));
  }

  // One thing. What kind it was; \p changes: as a tool would say it, \p what:
  // for those who read that it went wrong.
  int change(int step, ViewerPicture::Changes &changes, std::string &said) {
    TXsheet *xsh   = m_scene->getXsheet();
    const int kind = whole(20);
    std::string what;
    if (step % 10 == 0) m_column = whole(m_levels.size());
    const int column        = m_column;
    const TStageObjectId id = TStageObjectId::ColumnId(column);
    if (kind < 10) {
      // as a tool: it says which image it is on, and mostly where
      TRectD where = paint(column);
      changes.image =
          m_levels[column]->getFrame(shownIn(column), false).getPointer();
      if (whole(3)) {
        if (!TVectorImageP(m_levels[column]->getFrame(shownIn(column), false)))
          where = where.enlarge(1);
        changes.where    = placement(column) * where;
        m_options.column = column;
        what += "drawn on where it says, ";
      } else
        what += "drawn on somewhere, ";
      what += "column " + std::to_string(column);
      TPalette *palette = m_levels[whole(m_levels.size())]->getPalette();
      if (palette && whole(4) == 0) {  // and a colour, in the same picture
        palette->getStyle(1 + whole(3))->setMainColor(again());
        changes.palette = palette;
        what += ", and a colour";
      }
    } else if (kind == 10) {
      paint(whole(m_levels.size()));
      what += "drawn on, nothing said";
    } else if (kind == 11) {
      xsh->getStageObject(id)
          ->getParam(TStageObject::T_X)
          ->setDefaultValue(real(-1, 1));
      xsh->getStageObject(id)
          ->getParam(TStageObject::T_Angle)
          ->setDefaultValue(whole(2) * real(-30, 30));
      // placed differently is always seen
      changes.image = m_levels[0]->getFrame(TFrameId(1), false).getPointer();
      what += "column moved";
    } else if (kind == 12) {
      xsh->getColumn(column)->setOpacity(whole(2) ? 255 : whole(256));
      changes.image = m_levels[0]->getFrame(TFrameId(1), false).getPointer();
      what += "opacity";
    } else if (kind == 13) {
      xsh->getColumn(column)->setCamstandVisible(
          !xsh->getColumn(column)->isCamstandVisible());
      what += "column hidden or shown";
    } else if (kind == 14) {
      if (TPalette *palette = m_levels[column]->getPalette()) {
        const int n = 1 + whole(3);
        if (whole(2))  // as the style editor does it
          palette->setStyle(n, palette->getStyle(n)->clone());
        // (often one it had before)
        palette->getStyle(n)->setMainColor(whole(3) ? again() : colour());
        if (whole(4)) changes.palette = palette;
      }
      what += "a colour of the palette";
    } else if (kind == 15) {
      LevelProperties *p = m_levels[column]->getProperties();
      if (m_levels[column]->getType() == OVL_XSHLEVEL) {
        p->setDoPremultiply(whole(2));
        p->setWhiteTransp(whole(2));
      }
      what += "how the level is read";
    } else if (kind == 16) {
      m_options.view = TTranslation(real(-40, 40), real(-40, 40)) *
                       TScale(real(0.7, 1.4)) * m_options.view;
      changes.image  = m_levels[0]->getFrame(TFrameId(1), false).getPointer();
      what += "another view";
    } else if (kind == 17) {
      m_options.colorCard  = whole(2);
      m_options.fieldGuide = whole(2);
      m_options.camera     = whole(2);
      changes.image = m_levels[0]->getFrame(TFrameId(1), false).getPointer();
      what += "around the scene";
    } else if (kind == 18) {
      m_options.background =
          whole(2) ? TPixel32(128, 128, 128) : TPixel32(whole(256), 90, 90);
      what += "the background";
    } else {
      xsh->getStageObject(TStageObjectId::CameraId(0))
          ->getParam(TStageObject::T_X)
          ->setDefaultValue(real(-1, 1));
      what += "the camera";
    }
    said = what;
    return kind;
  }

  // Other frames, and marks for the onion skin. Not part of make(), nor of
  // change(): what a seed does without them stays what it was.
  static const int c_rows = 7;
  void addFrames() {
    TXsheet *xsh = m_scene->getXsheet();
    for (int column = 0; column < (int)m_levels.size(); ++column) {
      TXshSimpleLevel *sl = m_levels[column];
      for (int f = 2; f <= 4; ++f) {
        const TImageP image = sl->getFrame(TFrameId(1), false)->cloneImage();
        if (sl->getPalette()) image->setPalette(sl->getPalette());
        sl->setFrame(TFrameId(f), image);
      }
      // held for a while, some rows empty; one column that holds all along
      for (int row = 1; row < c_rows; ++row) {
        const int f = column == 2 ? 1 : 1 + (row / (1 + column % 3)) % 4;
        if (whole(8) || column == 2)
          xsh->setCell(row, column, TXshCell(sl, TFrameId(f)));
      }
      if (column % 3 == 2) {  // not at the same place in every frame
        TStageObject *object =
            xsh->getStageObject(TStageObjectId::ColumnId(column));
        object->getParam(TStageObject::T_Y)->setKeyframe(TDoubleKeyframe(0, 0));
        object->getParam(TStageObject::T_Y)
            ->setKeyframe(TDoubleKeyframe(c_rows - 1, real(-1, 1)));
      }
    }
    xsh->updateFrameCount();
    for (int column = 0; column < (int)m_levels.size(); ++column)
      for (m_row = c_rows - 1; m_row > 0; --m_row) paint(column);
  }

  // The marks, or the row. The levels are as they were.
  std::string changeMarks() {
    OnionSkinMask &mask = m_options.onionSkin;
    const int by        = whole(9) - 4;
    switch (whole(9)) {
    case 0:
      mask.enable(!mask.isEnabled());
      return "onion skin on or off";
    case 1:
      mask.setIsWholeScene(!mask.isWholeScene());
      return "of all columns or one";
    case 2:
      mask.setFos(whole(c_rows + 2), whole(3));
      return "a fixed mark";
    case 3:
      if (mask.getFosCount())
        mask.setFosOpacity(mask.getFos(whole(mask.getFosCount())),
                           whole(4) ? real(0, 1) : -1);
      return "how much of a fixed one";
    case 4:
      if (mask.getMosCount())
        mask.setMosOpacity(mask.getMos(whole(mask.getMosCount())),
                           whole(4) ? real(0, 1) : -1);
      return "how much of one";
    case 5:
      m_options.column = whole(m_levels.size());
      return "another column";
    case 6:
      m_row = whole(c_rows);
      return "another row";
    case 7:
      m_options.isPlaying = !m_options.isPlaying;
      return "playing or not";
    default:
      mask.enable(true);
      if (by) mask.setMos(by, whole(3));
      return "a mark";
    }
  }
};

#endif
