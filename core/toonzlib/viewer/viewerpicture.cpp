#include "toonz/viewer/viewerpicture.h"

#include "toonz/sceneproperties.h"
#include "toonz/stagevisitor.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "tvectorrasterizer.h"

#include <algorithm>
#include <cmath>

namespace {

TCanvasAffine canvasAffine(const TAffine &a) {
  return TCanvasAffine(a.a11, a.a12, a.a13, a.a21, a.a22, a.a23);
}

// Where the current camera is, as the viewer places its box.
TAffine cameraPlacement(TXsheet *xsh, int row) {
  TStageObject *camera =
      xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
  return camera->getPlacement(row) * TScale((1000 + camera->getZ(row)) / 1000);
}

}  // namespace

//-----------------------------------------------------------------------------

TAffine ViewerPicture::fitCamera(ToonzScene *scene, int row,
                                 const TDimension &size, double part) {
  const TRectD camera = cameraPlacement(scene->getXsheet(), row) *
                        scene->getCurrentCamera()->getStageRect();
  if (camera.getLx() <= 0 || camera.getLy() <= 0) return TAffine();
  const double scale =
      part * std::min(size.lx / camera.getLx(), size.ly / camera.getLy());
  return TScale(scale) *
         TTranslation(-0.5 * (camera.getP00() + camera.getP11()));
}

//-----------------------------------------------------------------------------

bool ViewerPicture::draw(const TRaster32P &ras, ToonzScene *scene, int row,
                         const Options &options) {
  if (!TVectorRasterizer::isAvailable()) return false;

  TXsheet *xsh = scene->getXsheet();
  // to the raster's pixels, from its bottom left corner
  const TAffine view =
      TTranslation(0.5 * ras->getLx(), 0.5 * ras->getLy()) * options.view;
  const TAffine cameraAff = view * cameraPlacement(xsh, row);
  const TRectD camera     = scene->getCurrentCamera()->getStageRect();

  TStageObject *table  = xsh->getStageObject(TStageObjectId::TableId);
  const TAffine tableAff = view * table->getPlacement(row);
  TStageObject *cameraObject =
      xsh->getStageObject(xsh->getStageObjectTree()->getCurrentCameraId());
  TAffine unused;
  const bool tableVisible = TStageObject::perspective(
      unused, cameraObject->getPlacement(row), cameraObject->getZ(row),
      table->getPlacement(row), table->getZ(row), 0);

  // What is given in the camera's or the table's coordinates.
  const auto under = [](TCanvas &canvas, const TAffine &aff, auto paint) {
    canvas.save();
    canvas.concat(canvasAffine(aff));
    paint();
    canvas.restore();
  };

  ras->fill(options.background);
  bool drawn = TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
    if (options.table && tableVisible)
      under(canvas, tableAff, [&] {
        ViewerOverlay::drawTable(canvas, options.tableColor,
                                 options.background);
      });
    if (options.colorCard)
      under(canvas, cameraAff, [&] {
        TPixel32 color = scene->getProperties()->getBgColor();
        color.m        = 255;
        ViewerOverlay::drawColorCard(canvas, camera, color);
      });
  });
  if (!drawn) return false;

  ToonzScene::drawFrame(ras, options.view, ToonzScene::getFrameVisualSettings(),
                        false, [&](Stage::RasterPainter &painter) {
                          Stage::visit(painter, scene, xsh, row);
                        });

  return TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
    if (options.fieldGuide)
      under(canvas, tableAff, [&] {
        const TSceneProperties *properties = scene->getProperties();
        ViewerOverlay::drawFieldGuide(canvas, properties->getFieldGuideSize(),
                                      properties->getFieldGuideAspectRatio(),
                                      options.text);
      });
    under(canvas, cameraAff, [&] {
      if (options.camera) {
        const auto line = ViewerOverlay::CameraLine::Dashed;
        ViewerOverlay::drawCameraBox(canvas, camera, canvas.pixelSize(), line);
        ViewerOverlay::drawCameraName(canvas, camera, cameraObject->getName(),
                                      line, options.text);
      }
      if (options.safeAreas)
        ViewerOverlay::drawSafeAreas(canvas, camera, options.safeAreaList);
    });
  });
}
