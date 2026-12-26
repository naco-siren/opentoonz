// The viewer's 3D view and the meshes of a scene through the OpenGL canvas,
// against what drew them until step 5 of doc/nexttoonz_phase3_canvas.md.
//
// namespace Old is that code, copied from fbcb628ff
// (toonzglview/stagevisitorgl.cpp, toonz/viewerdraw.cpp) with what it read
// from TApp turned into arguments. Both are drawn in the same context. Old is
// only there to compare with, for no other use; it goes when the OpenGL
// canvas goes (question Q6).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tcanvasutil.h"
#include "tgl.h"
#include "tglcanvasbridge.h"
#include "tmeshimage.h"
#include "tofflinegl.h"
#include "traster.h"
#include "tvectorrasterizer.h"

#include "ext/meshutils.h"
#include "ext/plasticdeformerstorage.h"
#include "ext/plasticskeletondeformation.h"

#include "toonz/onionskinmask.h"
#include "toonz/openglpainter.h"
#include "toonz/stage.h"
#include "toonz/stage2.h"
#include "toonz/stagevisitor.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txshcolumn.h"
#include "toonz/txshsimplelevel.h"
#include "toonz/viewer/stagemesh.h"
#include "toonz/viewer/viewer3d.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <vector>

namespace Old {

using namespace Stage;

//! Draw orthogonal projection of \b bbox onto x-axis and y-axis.
void draw3DShadow(const TRectD &bbox, double z, double phi) {
  // Not the most elegant solution

  double a = bigBoxSize[0];
  double b = bigBoxSize[1];

  glColor3d(0.9, 0.9, 0.86);
  glBegin(GL_LINE_STRIP);
  glVertex3d(bbox.x0, bbox.y0, z);
  glVertex3d(bbox.x0, bbox.y1, z);
  glVertex3d(bbox.x1, bbox.y1, z);
  glVertex3d(bbox.x1, bbox.y0, z);
  glVertex3d(bbox.x0, bbox.y0, z);
  glEnd();

  double y = -b;
  double x = phi >= 0 ? a : -a;

  double xm = 0.5 * (bbox.x0 + bbox.x1);
  double ym = 0.5 * (bbox.y0 + bbox.y1);

  if (bbox.y0 > y) {
    glBegin(GL_LINE_STRIP);
    glVertex3d(xm, y, z);
    glVertex3d(xm, bbox.y0, z);
    glEnd();
  } else if (bbox.y1 < y) {
    glBegin(GL_LINE_STRIP);
    glVertex3d(xm, y, z);
    glVertex3d(xm, bbox.y1, z);
    glEnd();
  }

  if (bbox.x0 > x) {
    glBegin(GL_LINE_STRIP);
    glVertex3d(x, ym, z);
    glVertex3d(bbox.x0, ym, z);
    glEnd();
  } else if (bbox.x1 < x) {
    glBegin(GL_LINE_STRIP);
    glVertex3d(x, ym, z);
    glVertex3d(bbox.x1, ym, z);
    glEnd();
  }

  glColor3d(0.0, 0.0, 0.0);

  glBegin(GL_LINE_STRIP);
  glVertex3d(bbox.x0, -b, z);
  glVertex3d(bbox.x1, -b, z);
  glEnd();

  glBegin(GL_LINE_STRIP);
  glVertex3d(x, bbox.y0, z);
  glVertex3d(x, bbox.y1, z);
  glEnd();
}

//-----------------------------------------------------------------------------

void onMeshImage(TMeshImage *mi, const Stage::Player &player,
                 const ImagePainter::VisualSettings &vs,
                 const TAffine &viewAff) {
  assert(mi);

  static const double soMinColor[4]  = {0.0, 0.0, 0.0,
                                        0.6};  // Translucent black
  static const double soMaxColor[4]  = {1.0, 1.0, 1.0,
                                        0.6};  // Translucent white
  static const double rigMinColor[4] = {0.0, 1.0, 0.0,
                                        0.6};  // Translucent green
  static const double rigMaxColor[4] = {1.0, 0.0, 0.0, 0.6};  // Translucent red

  bool doOnionSkin    = (player.m_onionSkinDistance != c_noOnionSkin);
  bool onionSkinImage = doOnionSkin && (player.m_onionSkinDistance != 0);
  bool drawMeshes =
      vs.m_plasticVisualSettings.m_drawMeshesWireframe && !onionSkinImage;
  bool drawSO = vs.m_plasticVisualSettings.m_drawSO && !onionSkinImage;
  bool drawRigidity =
      vs.m_plasticVisualSettings.m_drawRigidity && !onionSkinImage;

  // Currently skipping onion skinned meshes
  if (onionSkinImage) return;

  // Build dpi
  TPointD meshSlDpi(player.m_sl->getDpi(player.m_fid, 0));
  assert(meshSlDpi.x != 0.0 && meshSlDpi.y != 0.0);

  // Build reference change affines

  const TAffine &worldMeshToMeshAff =
      TScale(meshSlDpi.x / Stage::inch, meshSlDpi.y / Stage::inch);
  const TAffine &meshToWorldMeshAff =
      TScale(Stage::inch / meshSlDpi.x, Stage::inch / meshSlDpi.y);
  const TAffine &worldMeshToWorldAff = player.m_placement;

  const TAffine &meshToWorldAff = worldMeshToWorldAff * meshToWorldMeshAff;

  // Prepare OpenGL
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  glEnable(GL_LINE_SMOOTH);

  // Push mesh coordinates
  glPushMatrix();
  tglMultMatrix(viewAff * meshToWorldAff);

  // Fetch deformation
  PlasticSkeletonDeformation *deformation = 0;
  double sdFrame;

  if (vs.m_plasticVisualSettings.m_applyPlasticDeformation &&
      player.m_column >= 0) {
    TXshColumn *column = player.m_xsh->getColumn(player.m_column);

    if (column != vs.m_plasticVisualSettings.m_showOriginalColumn) {
      TStageObject *playerObj = player.m_xsh->getStageObject(
          TStageObjectId::ColumnId(player.m_column));

      deformation = playerObj->getPlasticSkeletonDeformation().getPointer();
      sdFrame     = playerObj->paramsTime(player.m_frame);
    }
  }

  if (deformation) {
    // Retrieve the associated plastic deformers data (this may eventually
    // update the deforms)
    const PlasticDeformerDataGroup *dataGroup =
        PlasticDeformerStorage::instance()->process(
            sdFrame, mi, deformation, deformation->skeletonId(sdFrame),
            worldMeshToMeshAff);

    // Draw faces first
    if (drawSO)
      tglDrawSO(*mi, (double *)soMinColor, (double *)soMaxColor, dataGroup,
                true);

    if (drawRigidity)
      tglDrawRigidity(*mi, (double *)rigMinColor, (double *)rigMaxColor,
                      dataGroup, true);

    // Draw edges next
    if (drawMeshes) {
      glColor4d(0.0, 1.0, 0.0, 0.7 * player.m_opacity / 255.0);  // Green
      tglDrawEdges(*mi, dataGroup);  // The mesh must be deformed
    }
  } else {
    // Draw un-deformed data

    // Draw faces first
    if (drawSO) tglDrawSO(*mi, (double *)soMinColor, (double *)soMaxColor);

    if (drawRigidity)
      tglDrawRigidity(*mi, (double *)rigMinColor, (double *)rigMaxColor);

    // Just draw the mesh image next
    if (drawMeshes) {
      glColor4d(0.0, 1.0, 0.0, 0.7 * player.m_opacity / 255.0);  // Green
      tglDrawEdges(*mi);
    }
  }

  // Cleanup OpenGL
  glPopMatrix();

  glDisable(GL_LINE_SMOOTH);
  glDisable(GL_BLEND);
}

//-----------------------------------------------------------------------------

inline T3DPointD make3dPoint(const TPointD &p, double z) {
  return T3DPointD(p.x, p.y, z);
}
inline void glVertex(const T3DPointD &p) { glVertex3d(p.x, p.y, p.z); }

void draw3DCamera(const TPointD cameraCorners[4], double zcam, double zmin,
                  double zcur, bool cameraRef, double phi) {
  double znear = 1000 + zcam - 100;

  TPointD cameraCenter = 0.5 * (cameraCorners[0] + cameraCorners[2]);

  T3DPointD cage[4][4];
  std::vector<double> cageZ;
  cageZ.push_back(znear);
  double ztable = 0;
  if (ztable < znear) cageZ.push_back(ztable);
  if (zmin < znear) cageZ.push_back(zmin);

  if (zcur < znear) cageZ.push_back(zcur);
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
  glDisable(GL_LINE_STIPPLE);
}

}  // namespace Old

namespace {

const int kWidth = 900, kHeight = 700;

// Draws as the viewer does: pixels from its centre, any depth, whatever is
// drawn later on top.
TRaster32P draw(const std::function<void()> &paint) {
  static TOfflineGL *gl = new TOfflineGL(TDimension(kWidth, kHeight));
  gl->makeCurrent();
  glViewport(0, 0, kWidth, kHeight);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glOrtho(0, kWidth, 0, kHeight, -4000, 4000);
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glTranslatef(0.375, 0.375, 0);
  glTranslated(kWidth * .5, kHeight * .5, 0);
  glClearColor(.5, .5, .5, 1);
  glEnable(GL_DEPTH_TEST);
  glDepthFunc(GL_ALWAYS);
  glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
  glPushMatrix();
  paint();
  glPopMatrix();
  glDisable(GL_DEPTH_TEST);
  EXPECT_EQ(glGetError(), (GLenum)GL_NO_ERROR);
  const TRaster32P ras = gl->getRaster()->clone();
  gl->doneCurrent();
  return ras;
}

int differing(const TRaster32P &a, const TRaster32P &b) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) n += a->pixels(y)[x] != b->pixels(y)[x];
  return n;
}

int drawn(const TRaster32P &a) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x)
      n += a->pixels(y)[x] != a->pixels(0)[0];
  return n;
}

// SceneViewer::mult3DMatrix()
void multLook(const Viewer3D::Look &look) {
  glTranslated(look.pan.x, look.pan.y, 0);
  glScaled(look.zoom, look.zoom, 1);
  glRotated(look.theta, 1, 0, 0);
  glRotated(look.phi, 0, 1, 0);
}

std::vector<Viewer3D::Look> looks() {
  std::vector<Viewer3D::Look> all;
  for (double theta : {0.0, 20.0, 45.5, 90.0})
    for (double phi : {-90.0, -31.25, 0.0, 30.0, 77.7})
      for (double zoom : {0.21, 0.83}) {
        Viewer3D::Look look;
        look.pan = TPointD(13.5, -40.25), look.zoom = zoom;
        look.phi = phi, look.theta = theta;
        all.push_back(look);
      }
  return all;
}

// The players of a scene's frame whose image is a mesh.
class Meshes final : public Stage::Visitor {
public:
  std::vector<Stage::Player> players;
  Meshes(const ImagePainter::VisualSettings &vs) : Visitor(vs) {}
  void onImage(const Stage::Player &player) override {
    if (TMeshImageP(player.image())) players.push_back(player);
  }
  void onRasterImage(TRasterImage *, const Stage::Player &) override {}
  void enableMask() override {}
  void disableMask() override {}
  void beginMask() override {}
  void endMask() override {}
};

}  // namespace

// The projection is the one the OpenGL matrices make.
TEST(Viewer3DGl, ProjectsAsTheMatrices) {
  draw([] {
    for (const Viewer3D::Look &look : looks()) {
      glPushMatrix();
      glLoadIdentity();
      multLook(look);
      double m[16];
      glGetDoublev(GL_MODELVIEW_MATRIX, m);
      glPopMatrix();
      for (const T3DPointD &p :
           {T3DPointD(500, -500, 1000), T3DPointD(-120, 33, -700)}) {
        const TPointD q = look.project(p);
        EXPECT_NEAR(q.x, m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12], 1e-2);
        EXPECT_NEAR(q.y, m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13], 1e-2);
      }
    }
  });
}

// (The old code gets 0 for the depth: it moved the shadows by it twice, once
// by the matrix and once by the vertices, known issue 166.)
TEST(Viewer3DGl, LayerShadows) {
  for (const Viewer3D::Look &look : looks())
    for (const TRectD &layer :
         {TRectD(-200, -120, 180, 140), TRectD(520, -700, 800, -520)}) {
      const auto place = [&] {
        multLook(look);
        glTranslated(0, 0, 150);
      };
      const TRaster32P before = draw([&] {
        place();
        Old::draw3DShadow(layer, 0, look.phi);
      });
      const TRaster32P after = draw([&] {
        place();
        TLegacyGlCanvas gl;
        Viewer3D::drawLayerShadow(gl.canvas(), layer, look.phi);
      });
      EXPECT_EQ(differing(before, after), 0)
          << look.phi << " " << look.theta << " " << look.zoom;
    }
}

// The pixels of either picture that the other has nowhere within one pixel.
int apart(const TRaster32P &a, const TRaster32P &b) {
  int n = 0;
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      if (a->pixels(y)[x] == b->pixels(y)[x]) continue;
      for (bool turn : {false, true}) {
        const TRaster32P &of = turn ? b : a, &in = turn ? a : b;
        const TPixel32 p = of->pixels(y)[x];
        bool found       = false;
        for (int v = std::max(0, y - 1); v <= std::min(a->getLy() - 1, y + 1); ++v)
          for (int u = std::max(0, x - 1); u <= std::min(a->getLx() - 1, x + 1); ++u)
            found = found || in->pixels(v)[u] == p;
        n += !found;
      }
    }
  return n;
}

// The camera is projected before it is drawn, so rounding may move a line by a
// pixel: seen edge on, it is one line, between two columns of pixels.
TEST(Viewer3DGl, Camera) {
  const TPointD corners[4] = {TPointD(-310, -170), TPointD(300, -180),
                              TPointD(310, 170), TPointD(-300, 180)};
  int views = 0, changed = 0, most = 0;
  for (const Viewer3D::Look &look : looks())
    for (bool reference : {false, true}) {
      const double zcam = 20, zmin = -250, zcur = 130;
      const TRaster32P before = draw([&] {
        multLook(look);
        Old::draw3DCamera(corners, zcam, zmin, zcur, reference, look.phi);
      });
      const TRaster32P after = draw([&] {
        TLegacyGlCanvas gl;
        Viewer3D::drawCamera(gl.canvas(), look, corners, zcam,
                             {1000 + zcam - 100, 0, zmin, zcur}, reference);
      });
      const int n = differing(before, after);
      ++views, changed += n > 0, most = std::max(most, n);
      EXPECT_LE(apart(before, after), 4)
          << look.phi << " " << look.theta << " " << look.zoom;
    }
  RecordProperty("views", views);
  RecordProperty("changed", changed);
  RecordProperty("most", most);
  std::printf("%d of %d views differ, by %d pixels at most\n", changed, views,
              most);
}

TEST(StageMeshGl, WhatTheViewerShowsOfAMesh) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/plastic_basic.tnz"));
  ImagePainter::VisualSettings vs;
  PlasticVisualSettings &pvs = vs.m_plasticVisualSettings;
  int compared               = 0;
  for (int row : {0, 5}) {
    Meshes meshes(vs);
    Stage::visit(meshes, &scene, scene.getXsheet(), row);
    ASSERT_FALSE(meshes.players.empty());
    for (const Stage::Player &player : meshes.players)
      for (int what = 1; what < 8; ++what)
        for (bool deformed : {false, true})
          for (const TAffine &view :
               {TAffine(), TTranslation(7.3, -11.1) * TRotation(19) * TScale(2.3)}) {
            pvs.m_drawMeshesWireframe      = what & 1;
            pvs.m_drawSO                   = what & 2;
            pvs.m_drawRigidity             = what & 4;
            pvs.m_applyPlasticDeformation  = deformed;
            const TMeshImageP mi           = player.image();
            const TRaster32P before = draw(
                [&] { Old::onMeshImage(mi.getPointer(), player, vs, view); });
            const TRaster32P after = draw([&] {
              glEnable(GL_BLEND);
              glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
              glEnable(GL_LINE_SMOOTH);
              {
                TLegacyGlCanvas gl;
                StageMesh::draw(gl.canvas(), mi.getPointer(), player, vs, view);
              }
              glDisable(GL_LINE_SMOOTH);
              glDisable(GL_BLEND);
            });
            EXPECT_EQ(differing(before, after), 0)
                << "row " << row << " what " << what << " deformed " << deformed;
            EXPECT_GT(drawn(before), 100);
            ++compared;
          }
  }
  EXPECT_GT(compared, 20);
}

//-----------------------------------------------------------------------------
// The desktop's painter itself.

namespace {

// A frame of the 3D view, without the box and the camera. \p depth: that of
// the farthest layer.
TRaster32P draw3dView(ToonzScene &scene, const Viewer3D::Look &look,
                      double *depth = nullptr) {
  return draw([&] {
    multLook(look);
    const OnionSkinMask noOnionSkin;
    Stage::VisitArgs args;
    args.m_scene    = &scene;
    args.m_xsh      = scene.getXsheet();
    args.m_row      = 0;
    args.m_col      = -1;
    args.m_osm      = &noOnionSkin;
    args.m_camera3d = true;
    ImagePainter::VisualSettings vs;
    Stage::OpenGlPainter painter(TAffine(), TRect(), vs, true, false);
    painter.enableCamera3D(true);
    painter.setPhi(look.phi);
    Stage::visit(painter, args);
    if (depth) *depth = painter.getMinZ();
  });
}

}  // namespace

// Known issue 166. There is no perspective: a layer that is moved back, with
// everything that belongs to it, is the same picture a bit to the side.
TEST(OpenGlPainter3D, ALayersShadowsAreAtItsDepth) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/vector_basic.tnz"));
  Viewer3D::Look look;
  look.zoom = 0.4, look.phi = 30, look.theta = 20;

  TStageObject *column =
      scene.getXsheet()->getStageObject(TStageObjectId::ColumnId(0));
  column->getParam(TStageObject::T_Z)->setDefaultValue(-250);
  double depth          = 0;
  const TRaster32P back = draw3dView(scene, look, &depth);
  ASSERT_EQ(depth, -250);

  column->getParam(TStageObject::T_Z)->setDefaultValue(0);
  const TRaster32P front = draw3dView(scene, look);
  EXPECT_GT(differing(back, front), 2000);

  Viewer3D::Look moved = look;
  moved.pan            = look.project(T3DPointD(0, 0, depth));
  const TRaster32P same = draw3dView(scene, moved);
  // (0 on macOS; with the old depth 2748)
  EXPECT_LT(differing(back, same), 60);
}

// Known issue 167: a deformed image that is half opaque lets half of what is
// behind it through, and keeps half of its colours. (They were multiplied by
// the opacity twice.)
TEST(OpenGlPainterPlastic, OpacityDoesNotDarkenTheColours) {
  ToonzScene scene;
  scene.load(nexttoonz_test::fixturePath("scenes/plastic_basic.tnz"));
  ImagePainter::VisualSettings vs;
  vs.m_plasticVisualSettings.m_drawMeshesWireframe = false;
  const auto picture = [&](int opacity) {
    scene.getXsheet()->getColumn(0)->setOpacity(opacity);
    return draw([&] {
      Stage::OpenGlPainter painter(TScale(0.6), TRect(), vs, true, false);
      Stage::visit(painter, &scene, scene.getXsheet(), 5);
    });
  };
  const TRaster32P opaque = picture(255), half = picture(128);
  const TPixel32 back     = opaque->pixels(0)[0];
  int checked             = 0;
  for (int y = 0; y < kHeight; ++y)
    for (int x = 0; x < kWidth; ++x) {
      const TPixel32 full = opaque->pixels(y)[x], seen = half->pixels(y)[x];
      if (full != TPixel32(90, 170, 240)) continue;
      ++checked;
      ASSERT_NEAR(seen.r, (full.r * 128 + back.r * 127) / 255, 2);
      ASSERT_NEAR(seen.g, (full.g * 128 + back.g * 127) / 255, 2);
      ASSERT_NEAR(seen.b, (full.b * 128 + back.b * 127) / 255, 2);
    }
  EXPECT_GT(checked, 5000);
}
