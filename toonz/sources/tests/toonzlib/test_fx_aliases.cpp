// The alias of a result is what the renderer and its caches go by to tell
// whether two requests are the same picture, and the renderer draws a frame
// once for all frames of the same alias: whatever goes into the picture must
// be in its alias exactly (known issue 150). The fxs of tnzbase are tested
// in tests/core (test_trenderer.cpp, test_tparam.cpp); here, the Plastic
// deformation's.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "ext/plasticskeleton.h"
#include "ext/plasticskeletondeformation.h"
#include "toonz/plasticdeformerfx.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/tstageobject.h"
#include "toonz/txsheet.h"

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
