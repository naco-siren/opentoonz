

#include "viewerdraw.h"
#include "tapp.h"
#include "toonz/txsheethandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/tframehandle.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/cleanupparameters.h"
#include "sceneviewer.h"
#include "ruler.h"

#include "tgl.h"
#include "tglcanvasbridge.h"
#include "trop.h"
#include "toonz/txsheet.h"
#include "toonz/toonzscene.h"
#include "toonz/sceneproperties.h"
#include "toonz/tstageobjectid.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectspline.h"
#include "tstroke.h"
#include "toonz/stage2.h"
#include "toonz/tcamera.h"
#include "toonz/tproject.h"
#include "toonz/preferences.h"
#include "toonz/viewer/vieweroverlay.h"
#include "toonz/toonzfolders.h"
#include "toonzqt/gutil.h"
#include "tconvert.h"

#include "tenv.h"
#include "tsystem.h"
#include "tfilepath_io.h"
#include "tstream.h"

#include "subcameramanager.h"

#include <QColor>
#include <QSettings>
#include <QStringList>

TEnv::StringVar EnvSafeAreaName("SafeAreaName", "PR_safe");

/* TODO, move to include */
void getSafeAreaSizeList(QList<QList<double>> &_sizeList);

//=============================================================================
//=============================================================================
// SafeAreaData
//-----------------------------------------------------------------------------

void getSafeAreaSizeList(QList<QList<double>> &_sizeList) {
  static QList<QList<double>> sizeList;

  static TFilePath projectPath;
  static QString safeAreaName;

  TFilePath fp                = TEnv::getConfigDir();
  QString currentSafeAreaName = QString::fromStdString(EnvSafeAreaName);

  if (fp != projectPath || currentSafeAreaName != safeAreaName) {
    sizeList.clear();

    projectPath  = fp;
    safeAreaName = currentSafeAreaName;

    std::string safeAreaFileName = "safearea.ini";

    while (!TFileStatus(fp + safeAreaFileName).doesExist() && !fp.isRoot() &&
           fp.getParentDir() != TFilePath())
      fp = fp.getParentDir();

    fp = fp + safeAreaFileName;

    if (TFileStatus(fp).doesExist()) {
      QSettings settings(toQString(fp), QSettings::IniFormat);

      // find the current safearea name from the list
      QStringList groups = settings.childGroups();
      for (int g = 0; g < groups.size(); g++) {
        settings.beginGroup(groups.at(g));
        // If found, get the safe area setting values
        if (safeAreaName == settings.value("name", "").toString()) {
          // enter area group
          settings.beginGroup("area");

          QStringList keys = settings.childKeys();
          for (int i = 0; i < keys.size(); i++) {
            QList<QVariant> tmp =
                settings.value(keys.at(i), QList<QVariant>()).toList();
            QList<double> val_list;
            for (int j = 0; j < tmp.size(); j++)
              val_list.push_back(tmp.at(j).toDouble());
            sizeList.push_back(val_list);
          }

          // close area group
          settings.endGroup();

          settings.endGroup();
          break;
        }
        settings.endGroup();
      }
      // If not found, then put some temporal values..
      if (sizeList.isEmpty()) {
        QList<double> tmpList0, tmpList1;
        tmpList0 << 80.0 << 80.0;
        tmpList1 << 90.0 << 90.0;
        sizeList << tmpList0 << tmpList1;
      }
    }
  }

  _sizeList = sizeList;
}

//-----------------------------------------------------------------------------
namespace {
//-----------------------------------------------------------------------------

// da spostare in tgl.h?

inline void glVertex(const T3DPointD &p) { glVertex3d(p.x, p.y, p.z); }

//-----------------------------------------------------------------------------

T3DPointD make3dPoint(const TPointD &p, double z) {
  return T3DPointD(p.x, p.y, z);
}

//-----------------------------------------------------------------------------
/*
void getCameraSection(T3DPointD points[4], int row, double z)
{
  TXsheet *xsh = TApp::instance()->getCurrentXsheet()->getXsheet();
  TStageObjectId cameraId = xsh->getStageObjectTree()->getCurrentCameraId();
  double camZ = xsh->getZ(cameraId, row);
  TAffine camAff = xsh->getPlacement(cameraId, row);

  TRectD cameraRect =
    TApp::instance()->getCurrentScene()->getScene()->getCurrentCamera()->getStageRect();

  TPointD p[4];
  p[0] = camAff * cameraRect.getP00();
  p[1] = camAff * cameraRect.getP10();
  p[2] = camAff * cameraRect.getP11();
  p[3] = camAff * cameraRect.getP01();
  TPointD center = 0.5*(p[0]+p[2]);

  double f = 1000;
  double sc = 1+(camZ-z)/f;

  for(int i=0;i<4;i++)
    points[i] = make3dPoint(center+sc*(p[i]-center), z);

}
*/

//-----------------------------------------------------------------------------
}  // namespace
//=============================================================================

//=============================================================================
// ViewerDraw
//-----------------------------------------------------------------------------

//-----------------------------------------------------------------------------
// The 2D overlays are drawn by toonz/viewer/vieweroverlay.h, on a canvas over the
// current OpenGL state (step 2 of doc/nexttoonz_phase3_canvas.md). Here is
// only where the application keeps what they need.

namespace {

// The canvas has no text yet: this draws it as the viewer always has.
void drawCanvasText(TCanvas &, const TPointD &pos, double scale,
                    const std::string &text, const TCanvasColor &color) {
  glColor4f(color.r, color.g, color.b, color.a);
  glPushMatrix();
  glTranslated(pos.x, pos.y, 0);
  glScaled(scale, scale, scale);
  tglDrawText(TPointD(), text);
  glPopMatrix();
}

TPixel32 viewerBackground() {
  return (ToonzCheck::instance()->getChecks() & ToonzCheck::eBlackBg)
             ? TPixel32::Black
             : Preferences::instance()->getViewerBgColor();
}

}  // namespace

/*! when camera view mode, draw the mask plane outside of the camera box
*/
void ViewerDraw::drawCameraMask(SceneViewer *viewer) {
  int x1, x2, y1, y2;
  viewer->rect().getCoords(&x1, &y1, &x2, &y2);
  TLegacyGlCanvas gl;
  // the camera mask has the color of the preview's background
  ViewerOverlay::drawCameraMask(gl.canvas(), TRectD(x1, y1, x2 + 1, y2 + 1),
                                getCameraRect(),
                                Preferences::instance()->getPreviewBgColor());
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawGuides(SceneViewer *viewer, double sc, Ruler *vr,
                            Ruler *hr) {
  ViewerOverlay::Guides guides;
  for (int i = 0; hr && i < hr->getGuideCount(); i++)
    guides.xs.push_back(hr->getGuide(i));
  for (int i = 0; vr && i < vr->getGuideCount(); i++)
    guides.ys.push_back(vr->getGuide(i));

  TRect clipRect = TRect(-20, -10, viewer->width() + 10, viewer->height() + 20);
  clipRect -=
      TPoint((clipRect.x0 + clipRect.x1) / 2, (clipRect.y0 + clipRect.y1) / 2);

  TLegacyGlCanvas gl;
  ViewerOverlay::drawGuides(gl.canvas(),
                            viewer->getViewMatrix().inv() * convert(clipRect),
                            sc, guides);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawColorcard(UCHAR channel) {
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();

  TPixel color = (ToonzCheck::instance()->getChecks() & ToonzCheck::eBlackBg)
                     ? TPixel::Black
                     : scene->getProperties()->getBgColor();
  if (channel == 0)
    color.m = 255;  // fondamentale: senno' non si vedono i fill con le texture
                    // in camera stand!
  else if (channel == TRop::MChan)
    color.r = color.g = color.b = color.m;
  else {
    color.r = channel & TRop::RChan ? color.r : 0;
    color.b = channel & TRop::BChan ? color.b : 0;
    color.g = channel & TRop::GChan ? color.g : 0;
  }
  TLegacyGlCanvas gl;
  ViewerOverlay::drawColorCard(gl.canvas(), getCameraRect(), color);
}

//-----------------------------------------------------------------------------

void ViewerDraw::draw3DCamera(unsigned long flags, double zmin, double phi) {
  bool cameraRef = 0 != (flags & ViewerDraw::CAMERA_REFERENCE);

  TApp *app               = TApp::instance();
  int frame               = app->getCurrentFrame()->getFrame();
  ToonzScene *scene       = app->getCurrentScene()->getScene();
  TXsheet *xsh            = scene->getXsheet();
  TStageObjectId cameraId = xsh->getStageObjectTree()->getCurrentCameraId();
  TAffine camAff          = xsh->getPlacement(cameraId, frame);
  double zcam             = xsh->getZ(cameraId, frame);
  TRectD rect             = getCameraRect();

  double znear = 1000 + zcam - 100;

  TPointD cameraCorners[4] = {camAff * rect.getP00(), camAff * rect.getP10(),
                              camAff * rect.getP11(), camAff * rect.getP01()};
  TPointD cameraCenter = 0.5 * (cameraCorners[0] + cameraCorners[2]);

  T3DPointD cage[4][4];
  std::vector<double> cageZ;
  cageZ.push_back(znear);
  double ztable = 0;
  if (ztable < znear) cageZ.push_back(ztable);
  if (zmin < znear) cageZ.push_back(zmin);

  int columnIndex = app->getCurrentColumn()->getColumnIndex();
  if (columnIndex >= 0) {
    TStageObjectId objId = TStageObjectId::ColumnId(columnIndex);
    double zcur          = xsh->getZ(objId, frame);
    if (zcur < znear) cageZ.push_back(zcur);
  }
  std::sort(cageZ.begin(), cageZ.end());
  int m = (int)cageZ.size();

  for (int i = 0; i < m; i++) {
    double z  = cageZ[i];
    double sc = (1000 + zcam - z) * 0.001;
    for (int j = 0; j < 4; j++)
      cage[i][j] =
          make3dPoint(cameraCenter + sc * (cameraCorners[j] - cameraCenter), z);
  }

  if (cameraRef) {
    glColor3d(1.0, 0.0, 1.0);
    glLineStipple(1, 0xFFFC);
  } else {
    glColor3d(1.0, 0.0, 0.0);
    glLineStipple(1, 0xCCCC);
  }
  glEnable(GL_LINE_STIPPLE);

  double yBigBox       = -Stage::bigBoxSize[1];
  double xBigBox       = Stage::bigBoxSize[0];
  if (phi < 0) xBigBox = -xBigBox;

  for (int i = 0; i < m; i++) {
    // ombre
    glColor3d(1.0, 0.8, 0.8);
    glBegin(GL_LINES);
    glVertex3d(cage[i][0].x, yBigBox, cageZ[i]);
    glVertex3d(cage[i][1].x, yBigBox, cageZ[i]);
    glVertex3d(xBigBox, cage[i][1].y, cageZ[i]);
    glVertex3d(xBigBox, cage[i][2].y, cageZ[i]);
    glEnd();

    glColor3d(1.0, 0.0, 0.0);
    glBegin(GL_LINE_STRIP);
    for (int j = 0; j < 4; j++) glVertex(cage[i][j]);
    glVertex(cage[i][0]);
    glEnd();
  }
  if (m >= 2) {
    // ombre
    glColor3d(1.0, 0.8, 0.8);
    glBegin(GL_LINES);
    glVertex3d(cage[0][0].x, yBigBox, cageZ[0]);
    glVertex3d(cage[m - 1][0].x, yBigBox, cageZ[m - 1]);
    glVertex3d(cage[0][1].x, yBigBox, cageZ[0]);
    glVertex3d(cage[m - 1][1].x, yBigBox, cageZ[m - 1]);
    glVertex3d(xBigBox, cage[0][1].y, cageZ[0]);
    glVertex3d(xBigBox, cage[m - 1][1].y, cageZ[m - 1]);
    glVertex3d(xBigBox, cage[0][2].y, cageZ[0]);
    glVertex3d(xBigBox, cage[m - 1][2].y, cageZ[m - 1]);
    glEnd();

    glColor3d(1.0, 0.0, 0.0);
    glBegin(GL_LINES);
    for (int j = 0; j < 4; j++) {
      glVertex(cage[0][j]);
      glVertex(cage[m - 1][j]);
    }

    glEnd();
  }
  /*

if(objId != cameraId)
{
glColor3d(1.0,0.0,1.0);
glBegin(GL_LINE_STRIP);
for(j=0;j<4;j++) glVertex(currentRect[j]);
glVertex(currentRect[0]);
glEnd();
}
*/

  glDisable(GL_LINE_STIPPLE);
  /*
glPushMatrix();
glTranslated(0,0,zcam);
drawCamera(flags);
glPopMatrix();
*/
}

//-----------------------------------------------------------------------------

TRectD ViewerDraw::getCameraRect() {
  if (CleanupPreviewCheck::instance()->isEnabled() ||
      CameraTestCheck::instance()->isEnabled())
    return TApp::instance()
        ->getCurrentScene()
        ->getScene()
        ->getProperties()
        ->getCleanupParameters()
        ->m_camera.getStageRect();
  else
    return TApp::instance()
        ->getCurrentScene()
        ->getScene()
        ->getCurrentCamera()
        ->getStageRect();
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawSafeArea() {
  QList<QList<double>> sizeList;
  getSafeAreaSizeList(sizeList);

  std::vector<ViewerOverlay::SafeArea> areas;
  for (const QList<double> &size : sizeList) {
    TPixel32 color = TPixel32::Red;
    if (size.size() == 5)
      color = TPixel32((int)size.at(2), (int)size.at(3), (int)size.at(4));
    areas.push_back({size.at(0), size.at(1), color});
  }
  TLegacyGlCanvas gl;
  ViewerOverlay::drawSafeAreas(gl.canvas(), getCameraRect(), areas);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawCameraGuide(const TRectD &rect) {
  // the caller goes on with the color and the line state it had
  glPushAttrib(GL_CURRENT_BIT | GL_LINE_BIT | GL_ENABLE_BIT);
  {
    TLegacyGlCanvas gl;
    ViewerOverlay::drawCameraGuide(gl.canvas(), rect);
  }
  glPopAttrib();
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawLevelBox(const TRectD &box) {
  // black, if the Black BG check is on
  const bool black = ToonzCheck::instance()->getChecks() & ToonzCheck::eBlackBg;
  TLegacyGlCanvas gl;
  ViewerOverlay::drawLevelBox(
      gl.canvas(), box,
      black ? TPixel32::Black
            : Preferences::instance()->getLevelEditorBoxColor());
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawPreviewPending(const TRectD &cameraRect) {
  TLegacyGlCanvas gl;
  ViewerOverlay::drawPreviewPending(gl.canvas(), cameraRect);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawMotionPath(const TAffine &viewMatrix, double pixelSize,
                                double devPixRatio) {
  TApp *app            = TApp::instance();
  TXsheet *xsh         = app->getCurrentXsheet()->getXsheet();
  TStageObjectId objId = app->getCurrentObject()->getObjectId();
  if (objId == TStageObjectId::NoneId) return;
  TStageObject *object  = xsh->getStageObject(objId);
  const TStroke *stroke = object && object->getSpline()
                              ? object->getSpline()->getStroke()
                              : nullptr;
  if (!stroke) return;

  const int frame                 = app->getCurrentFrame()->getFrame();
  const TStageObjectId cameraId   = xsh->getStageObjectTree()->getCurrentCameraId();
  const TAffine parent            = xsh->getParentPlacement(objId, frame);
  TAffine placement;
  TStageObject::perspective(placement, xsh->getPlacement(cameraId, frame),
                            xsh->getZ(cameraId, frame), parent,
                            xsh->getZ(objId, frame),
                            object->getGlobalNoScaleZ());

  ViewerOverlay::MotionPath path;
  path.selected = app->getCurrentObject()->isSpline();
  const int n =
      (int)(5 + (stroke->getLength() / std::max(0.1, pixelSize)) * 0.1);
  for (int i = 0; i < n; i++)
    path.line.push_back(stroke->getPoint((double)i / (double)(n - 1)));
  for (int i = 0; i * 4 < stroke->getControlPointCount(); i++)
    path.points.push_back(
        stroke->getPoint(stroke->getParameterAtControlPoint(i * 4)));
  path.hasCentre = true;
  path.centre =
      parent.inv() * TTranslation(xsh->getPlacement(objId, frame) *
                                  (Stage::inch * xsh->getCenter(objId, frame)));
  path.centreRadius = 5 * devPixRatio;

  const TAffine aff = viewMatrix * placement;
  TLegacyGlCanvas gl;
  gl.canvas().concat(
      TCanvasAffine(aff.a11, aff.a12, aff.a13, aff.a21, aff.a22, aff.a23));
  ViewerOverlay::drawMotionPath(gl.canvas(), path, drawCanvasText);
}

//-----------------------------------------------------------------------------

void ViewerDraw::clipToPixels(TCanvas &canvas, const TRect &pixels) {
  if (pixels.isEmpty()) return;
  const TCanvasAffine &m = canvas.transform();
  const TAffine toLocal =
      TAffine(m.a11, m.a12, m.a13, m.a21, m.a22, m.a23).inv();
  TCanvasPath path;
  for (const TPointD &corner :
       {TPointD(pixels.x0, pixels.y0), TPointD(pixels.x1 + 1, pixels.y0),
        TPointD(pixels.x1 + 1, pixels.y1 + 1),
        TPointD(pixels.x0, pixels.y1 + 1)}) {
    const TPointD p = toLocal * corner;
    if (path.isEmpty())
      path.moveTo({p.x, p.y});
    else
      path.lineTo({p.x, p.y});
  }
  canvas.clipPath(path.close(), TCanvasFillRule::NonZero,
                  TCanvasClipOp::Intersect, false);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawLocatorCross() {
  TLegacyGlCanvas gl;
  ViewerOverlay::drawLocatorCross(gl.canvas());
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawStatus(const TPointD &topLeft, double scale,
                            const QStringList &lines) {
  std::vector<std::string> texts;
  for (const QString &line : lines) texts.push_back(line.toStdString());
  TLegacyGlCanvas gl;
  ViewerOverlay::drawStatus(gl.canvas(), topLeft, scale, texts, drawCanvasText);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawCamera(unsigned long flags, double pixelSize) {
  const auto line = (flags & ViewerDraw::CAMERA_REFERENCE)
                        ? ViewerOverlay::CameraLine::Reference
                        : ViewerOverlay::CameraLine::Dashed;
  const bool cleanupPreview = CleanupPreviewCheck::instance()->isEnabled();
  const TRectD rect         = getCameraRect();

  TLegacyGlCanvas gl;
  ViewerOverlay::drawCameraBox(gl.canvas(), rect, pixelSize, line);

  if (!(flags & ViewerDraw::CAMERA_3D)) {
    std::string name = "Cleanup Camera";
    if (!cleanupPreview) {
      TXsheet *xsh = TApp::instance()->getCurrentScene()->getScene()->getXsheet();
      name         = xsh->getStageObject(
                    xsh->getStageObjectTree()->getCurrentCameraId())
                 ->getName();
    }
    ViewerOverlay::drawCameraName(gl.canvas(), rect, name, line,
                                  drawCanvasText);
  }

  // draw preview sub-camera
  if (!cleanupPreview && (flags & ViewerDraw::SUBCAMERA)) {
    PreviewSubCameraManager *inst = PreviewSubCameraManager::instance();
    TRect previewSubRect(inst->getEditingCameraInterestRect());
    if (previewSubRect.getLx() > 0 && previewSubRect.getLy() > 0)
      ViewerOverlay::drawSubCamera(
          gl.canvas(), inst->getEditingCameraInterestStageRect(), pixelSize);
  }
}

//-----------------------------------------------------------------------------

void ViewerDraw::draw3DFrame(double minZ, double phi) {
  double a = Stage::bigBoxSize[0];
  double b = Stage::bigBoxSize[1];
  double c = Stage::bigBoxSize[2];

  double d = phi < 0 ? -a : a;

  double z0 = minZ;
  double z1 = 1000;

  glColor3d(0.9, 0.9, 0.86);
  glBegin(GL_LINES);
  glVertex3d(-a, -b, z0);
  glVertex3d(-a, -b, z1);
  glVertex3d(a, -b, z0);
  glVertex3d(a, -b, z1);
  glVertex3d(d, b, z0);
  glVertex3d(d, b, z1);

  glVertex3d(-a, -b, z0);
  glVertex3d(a, -b, z0);
  glVertex3d(d, -b, z0);
  glVertex3d(d, b, z0);

  glVertex3d(-a, -b, z1);
  glVertex3d(a, -b, z1);
  glVertex3d(d, -b, z1);
  glVertex3d(d, b, z1);
  glEnd();

  glColor3d(0.7, 0.7, 0.7);
  glBegin(GL_LINES);
  glVertex3d(0, -b, z0);
  glVertex3d(0, -b, z1);
  glVertex3d(d, 0, z0);
  glVertex3d(d, 0, z1);
  glEnd();
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawFieldGuide() {
  TSceneProperties *sprop =
      TApp::instance()->getCurrentScene()->getScene()->getProperties();
  TLegacyGlCanvas gl;
  ViewerOverlay::drawFieldGuide(gl.canvas(), sprop->getFieldGuideSize(),
                                sprop->getFieldGuideAspectRatio(),
                                drawCanvasText);
}

//-----------------------------------------------------------------------------

void ViewerDraw::drawDisk(const QColor &tableColor) {
  TLegacyGlCanvas gl;
  ViewerOverlay::drawTable(
      gl.canvas(),
      TPixel32(tableColor.red(), tableColor.green(), tableColor.blue()),
      viewerBackground());
}
