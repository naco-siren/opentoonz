#include "toonz/viewer/viewerpicture.h"

#include "toonz/onionskinmask.h"
#include "toonz/sceneproperties.h"
#include "toonz/stage.h"
#include "toonz/stageplayer.h"
#include "toonz/stagevisitor.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "tvectorrasterizer.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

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

// How the scene is drawn in a viewer: as in a frame of the camera stand, and
// with the Plastic deformations, which icons leave out.
ImagePainter::VisualSettings visualSettings(
    const ViewerPicture::Options &options) {
  ImagePainter::VisualSettings vs = ToonzScene::getFrameVisualSettings();
  vs.m_forSceneIcon               = false;
  vs.m_plasticVisualSettings.m_drawMeshesWireframe = options.meshes;
  return vs;
}

// The depth of the farthest layer of a frame.
class Depth final : public Stage::Visitor {
public:
  double minZ = 0;
  Depth(const ImagePainter::VisualSettings &vs) : Visitor(vs) {}
  void onImage(const Stage::Player &player) override {
    minZ = std::min(minZ, player.m_z);
  }
  void onRasterImage(TRasterImage *, const Stage::Player &) override {}
  void enableMask() override {}
  void disableMask() override {}
  void beginMask() override {}
  void endMask() override {}
};

bool draw3d(const TRaster32P &ras, ToonzScene *scene, int row,
            const ViewerPicture::Options &options) {
  TXsheet *xsh                          = scene->getXsheet();
  const ImagePainter::VisualSettings vs = visualSettings(options);

  Stage::VisitArgs args;
  args.m_scene    = scene;
  args.m_xsh      = xsh;
  args.m_row      = row;
  args.m_col      = -1;
  args.m_camera3d = true;
  const OnionSkinMask noOnionSkin;
  args.m_osm = &noOnionSkin;

  Depth depth(vs);
  Stage::visit(depth, args);

  // the look's pixels are counted from the centre
  const auto drawOver = [&](const std::function<void(TCanvas &)> &paint) {
    return TVectorRasterizer::drawOnCanvas(ras, [&](TCanvas &canvas) {
      canvas.concat(
          TCanvasAffine::translation(0.5 * ras->getLx(), 0.5 * ras->getLy()));
      paint(canvas);
    });
  };

  if (!drawOver([&](TCanvas &canvas) {
        Viewer3D::drawBox(canvas, options.look, depth.minZ);
        if (!options.colorCard) return;
        canvas.concat(canvasAffine(options.look.plane(0) *
                                   cameraPlacement(xsh, row)));
        TPixel32 color = scene->getProperties()->getBgColor();
        color.m        = 255;
        ViewerOverlay::drawColorCard(
            canvas, scene->getCurrentCamera()->getStageRect(), color);
      }))
    return false;

  ToonzScene::drawFrame(ras, options.look.plane(0), vs, false,
                        [&](Stage::RasterPainter &painter) {
                          painter.setLook(&options.look);
                          Stage::visit(painter, args);
                        });
  if (!options.camera) return true;

  const TStageObjectId id = xsh->getStageObjectTree()->getCurrentCameraId();
  const TAffine camera    = xsh->getPlacement(id, row);
  const double cameraZ    = xsh->getZ(id, row);
  const TRectD rect       = scene->getCurrentCamera()->getStageRect();
  const TPointD corners[4] = {camera * rect.getP00(), camera * rect.getP10(),
                              camera * rect.getP11(), camera * rect.getP01()};
  const double near = 1000 + cameraZ - 100;
  std::vector<double> planes(1, near);
  if (0 < near) planes.push_back(0);
  if (depth.minZ < near) planes.push_back(depth.minZ);
  return drawOver([&](TCanvas &canvas) {
    Viewer3D::drawCamera(canvas, options.look, corners, cameraZ, planes, false);
  });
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
  if (options.in3d) {
    ras->fill(options.background);
    return draw3d(ras, scene, row, options);
  }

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

  ToonzScene::drawFrame(ras, options.view, visualSettings(options), false,
                        [&](Stage::RasterPainter &painter) {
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
