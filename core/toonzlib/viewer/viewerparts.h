#pragma once

#ifndef VIEWERPARTS_H
#define VIEWERPARTS_H

// What ViewerPicture's draw(), Kept and Tiles have in common: how the scene
// is visited, and what is drawn around it. Not for others.

#include "toonz/viewer/viewerpicture.h"

#include "toonz/onionskinmask.h"
#include "toonz/sceneproperties.h"
#include "toonz/stage.h"
#include "toonz/stagevisitor.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "tcanvasutil.h"

namespace ViewerParts {

// Where the current camera is, as the viewer places its box.
inline TAffine cameraPlacement(TXsheet *xsh, int row) {
  TStageObject *camera =
      xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
  return camera->getPlacement(row) * TScale((1000 + camera->getZ(row)) / 1000);
}

// How the scene is drawn in a viewer: as in a frame of the camera stand, and
// with the Plastic deformations, which icons leave out.
inline ImagePainter::VisualSettings visualSettings(
    const ViewerPicture::Options &options) {
  ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
  vs.m_forSceneIcon               = false;
  vs.m_plasticVisualSettings.m_drawMeshesWireframe = options.meshes;
  return vs;
}

// What is drawn around the scene: below it and above it.
class Surroundings {
  ToonzScene *m_scene;
  const ViewerPicture::Options &m_options;
  // to the raster's pixels, from its bottom left corner
  TAffine m_cameraAff, m_tableAff;
  TRectD m_camera;
  TStageObject *m_cameraObject;
  bool m_isTableVisible;

  // What is given in the camera's or the table's coordinates.
  template <class Paint>
  static void in(TCanvas &canvas, const TAffine &aff, Paint paint) {
    canvas.save();
    canvas.concat(toCanvas(aff));
    paint();
    canvas.restore();
  }

public:
  // origin: where the view's (0, 0) is
  Surroundings(const TPointD &origin, ToonzScene *scene, int row,
               const ViewerPicture::Options &options)
      : m_scene(scene), m_options(options) {
    TXsheet *xsh       = scene->getXsheet();
    const TAffine view = TTranslation(origin) * options.view;
    m_cameraAff        = view * cameraPlacement(xsh, row);
    m_camera           = scene->getCurrentCamera()->getStageRect();

    TStageObject *table = xsh->getStageObject(TStageObjectId::TableId);
    m_tableAff          = view * table->getPlacement(row);
    m_cameraObject =
        xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
    TAffine unused;
    m_isTableVisible = TStageObject::perspective(
        unused, m_cameraObject->getPlacement(row), m_cameraObject->getZ(row),
        table->getPlacement(row), table->getZ(row), 0);
  }

  void drawUnder(TCanvas &canvas) const {
    if (m_options.table && m_isTableVisible)
      in(canvas, m_tableAff, [&] {
        ViewerOverlay::drawTable(canvas, m_options.tableColor,
                                 m_options.background);
      });
    if (m_options.colorCard)
      in(canvas, m_cameraAff, [&] {
        TPixel32 color = m_scene->getProperties()->getBgColor();
        color.m        = 255;
        ViewerOverlay::drawColorCard(canvas, m_camera, color);
      });
  }

  void drawOver(TCanvas &canvas) const {
    if (m_options.fieldGuide)
      in(canvas, m_tableAff, [&] {
        const TSceneProperties *properties = m_scene->getProperties();
        ViewerOverlay::drawFieldGuide(canvas, properties->getFieldGuideSize(),
                                      properties->getFieldGuideAspectRatio(),
                                      m_options.text);
      });
    in(canvas, m_cameraAff, [&] {
      if (m_options.camera) {
        const auto line = ViewerOverlay::CameraLine::Dashed;
        ViewerOverlay::drawCameraBox(canvas, m_camera, canvas.pixelSize(),
                                     line);
        ViewerOverlay::drawCameraName(
            canvas, m_camera, m_cameraObject->getName(), line, m_options.text);
      }
      if (m_options.safeAreas)
        ViewerOverlay::drawSafeAreas(canvas, m_camera, m_options.safeAreaList);
    });
  }
};

inline void visitFrame(Stage::Visitor &visitor, ToonzScene *scene, int row,
                       const ViewerPicture::Options &options) {
  Stage::VisitArgs args;
  args.m_scene = scene;
  args.m_xsh   = scene->getXsheet();
  args.m_row   = row;
  args.m_col   = options.column;
  const OnionSkinMask noOnionSkin;
  args.m_osm = &noOnionSkin;
  Stage::visit(visitor, args);
}

}  // namespace ViewerParts

#endif  // VIEWERPARTS_H
