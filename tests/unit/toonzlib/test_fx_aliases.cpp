// The alias of a result is what the renderer and its caches go by to tell
// whether two requests are the same picture, and the renderer draws a frame
// once for all frames of the same alias: whatever goes into the picture must
// be in its alias exactly (known issue 150). The fxs of tnzbase are tested
// in tests/unit/tnzcore (test_trenderer.cpp, test_tparam.cpp); here, the Plastic
// deformation's, and the render data of the fxs that work on a level's
// drawings (known issue 151).

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "ext/plasticskeleton.h"
#include "ext/plasticskeletondeformation.h"
#include "toonz/plasticdeformerfx.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/tstageobject.h"
#include "toonz/txsheet.h"
#include "ttzpimagefx.h"

#include <algorithm>
#include <memory>
#include <string>

// The deformation had its angles and positions with 5 decimals.
TEST(FxAliases, APlasticDeformationIsInItsAliasExactly) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TProjectManager::instance()->initializeScene(scene.get());
  TXsheet *xsh = scene->getXsheet();

  TStageObject *meshObj = xsh->getStageObject(TStageObjectId::ColumnId(0));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  meshObj->setPlasticSkeletonDeformation(sd);
  PlasticSkeletonP skel(new PlasticSkeleton);
  sd->attach(1, skel.getPointer());
  int root = skel->addVertex(PlasticSkeletonVertex(TPointD(0, 0)), -1);
  int tip  = skel->addVertex(PlasticSkeletonVertex(TPointD(10, 0)), root);
  SkVD *vd = sd->vertexDeformation(1, tip);
  ASSERT_TRUE(vd);
  vd->m_params[SkVD::ANGLE]->setValue(0, 10.0);
  vd->m_params[SkVD::ANGLE]->setValue(1, 10.000001);

  PlasticDeformerFx *deformer = new PlasticDeformerFx;
  TRasterFxP fx(deformer);
  deformer->m_xsh = xsh;
  deformer->m_col = 0;
  TRenderSettings info;
  // after the last keyframe the angle stays as it is
  EXPECT_EQ(fx->getAlias(1, info), fx->getAlias(2, info));
  EXPECT_NE(fx->getAlias(0, info), fx->getAlias(1, info));

  // and a vertex moved by as little
  const std::string before = fx->getAlias(1, info);
  skel->moveVertex(tip, TPointD(10.000001, 0));
  EXPECT_NE(fx->getAlias(1, info), before);
}

// Known issue 151: the render data of the pencil line fxs (calligraphic,
// out border, blend, art contour) wrote its structs of parameters only: not
// its type, and for a calligraphic line m_upWDiagonal twice and never
// m_doWDiagonal. The data are filled here as CalligraphicFx fills them.
namespace {
TRasterFxRenderDataP calligraphic(Type type, double doWDiagonal,
                                  double thickness = 15) {
  std::string argv[8] = {"1",         "0.000000",   "50.000000",
                         std::to_string(doWDiagonal), "0.000000",
                         "50.000000", "100.000000", "15.000000"};
  SandorFxRenderData *data = new SandorFxRenderData(type, 8, argv, 0, 1);
  CalligraphicParams &params = data->m_callParams;
  params.m_accuracy          = 50;
  params.m_horizontal        = 100;
  params.m_colorIndex        = L"1";
  params.m_upWDiagonal       = 50;
  params.m_noise             = 0;
  params.m_doWDiagonal       = doWDiagonal;
  params.m_thickness         = thickness;
  params.m_vertical          = 0;
  return data;
}
}  // namespace

TEST(FxAliases, APencilLineFxsSettingsAreInItsRenderData) {
  TRasterFxRenderDataP a = calligraphic(Calligraphic, 50);
  TRasterFxRenderDataP same = calligraphic(Calligraphic, 50);
  EXPECT_EQ(a->toString(), same->toString());
  EXPECT_TRUE(*a == *same);
  TRasterFxRenderDataP diagonal = calligraphic(Calligraphic, 20);
  TRasterFxRenderDataP border   = calligraphic(OutBorder, 50);
  for (const TRasterFxRenderDataP &other : {diagonal, border}) {
    EXPECT_NE(a->toString(), other->toString());
    EXPECT_FALSE(*a == *other);
  }
}

// The blend reads its smoothness from the struct, exactly (known issue 150).
TEST(FxAliases, ABlendsSmoothnessIsInItsRenderDataExactly) {
  std::string argv[6] = {"1", "1", "10.000000", "5.000000", "0.000000", "1"};
  SandorFxRenderData *a = new SandorFxRenderData(BlendTz, 6, argv, 0, 1);
  SandorFxRenderData *b = new SandorFxRenderData(BlendTz, 6, argv, 0, 1);
  TRasterFxRenderDataP pa(a), pb(b);
  a->m_blendParams.m_smoothness = 10;
  b->m_blendParams.m_smoothness = 10.0000001;  // the same as text
  EXPECT_NE(pa->toString(), pb->toString());
  EXPECT_FALSE(*pa == *pb);
}

// and a palette filter's colours were written one after another: 1 and 12
// as 112.
TEST(FxAliases, APaletteFiltersColoursAreToldApart) {
  PaletteFilterFxRenderData a, b;
  a.m_colors = {1, 12};
  b.m_colors = {112};
  EXPECT_NE(a.toString(), b.toString());
}

// Known issue 152: a vector drawing is converted to a raster enlarged for the
// pencil line fxs on its column, by the last one's reach; a thicker one before
// it had its lines cut at the edge. The most of them, now.
TEST(FxAliases, APencilLineDrawingIsEnlargedForItsThickestFx) {
  std::vector<TRasterFxRenderDataP> fxs = {calligraphic(Calligraphic, 50, 40),
                                           calligraphic(Calligraphic, 50, 10)};
  EXPECT_EQ(getSandorEnlargement(fxs, 2.0), 80);
  std::reverse(fxs.begin(), fxs.end());
  EXPECT_EQ(getSandorEnlargement(fxs, 2.0), 80);
  EXPECT_EQ(getSandorEnlargement({}, 2.0), 1);  // none: a pixel, as before
}

// Known issue 153: an art contour draws its controller as patterns at the
// contour, scaled by its size times the render's scale; a vector drawing was
// enlarged for it by its size only, so at more than about 1.4 (HD and over,
// for a 16 inch camera) the patterns were cut at the drawing's enlarged edge.
TEST(FxAliases, AVectorDrawingIsEnlargedForAnArtContourAtItsScale) {
  std::string argv[12] = {"1", "0.3", "0.3", "0", "0",   "1",
                          "3", "3",   "0",   "0", "0",   "1"};
  SandorFxRenderData *data = new SandorFxRenderData(
      ArtAtContour, 12, argv, 0, 1, TRectD(0, 0, 100, 50));
  data->m_contourParams.m_maxSize = 0.3;
  std::vector<TRasterFxRenderDataP> fxs = {data};
  EXPECT_EQ(getSandorEnlargement(fxs, 1.0), 30);
  EXPECT_EQ(getSandorEnlargement(fxs, 2.0), 60);
}
