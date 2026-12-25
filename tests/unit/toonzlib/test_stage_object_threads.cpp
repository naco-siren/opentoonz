// Known issue 39: a stage object computes its placement for a frame lazily
// and keeps it in the object (the frame it is for, the placement, the local
// placement), and so does its parent; render threads, which share the
// scene's stage objects, asked for different frames at once and one could
// get the placement of another's frame, or half of it. The placements are
// now computed under a lock. Eight threads ask for the placement of a
// column under an animated pegbar, each for its own frames, and must get
// what one thread gets; ThreadSanitizer reported the races before.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tdoubleparam.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/txsheet.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectid.h"

#include <memory>
#include <thread>
#include <vector>

TEST(StageObjectThreads, PlacementsForManyFramesAtOnce) {
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TProjectManager::instance()->initializeScene(scene.get());
  TXsheet *xsh = scene->getXsheet();
  const TStageObjectId col = TStageObjectId::ColumnId(0);
  const TStageObjectId peg = TStageObjectId::PegbarId(0);
  TStageObject *pegbar     = xsh->getStageObject(peg);
  xsh->getStageObject(col)->setParent(peg);
  pegbar->getParam(TStageObject::T_X)->setValue(0, 0.0);
  pegbar->getParam(TStageObject::T_X)->setValue(63, 10.0);
  pegbar->getParam(TStageObject::T_Angle)->setValue(0, 0.0);
  pegbar->getParam(TStageObject::T_Angle)->setValue(63, 90.0);
  xsh->getStageObject(col)->getParam(TStageObject::T_Y)->setValue(0, 1.0);
  xsh->getStageObject(col)->getParam(TStageObject::T_Y)->setValue(63, -1.0);

  const int frames = 64;
  std::vector<TAffine> expected(frames);
  for (int f = 0; f < frames; ++f) expected[f] = xsh->getPlacement(col, f);
  ASSERT_NE(expected[0].a13, expected[63].a13);

  std::vector<int> wrong(8, 0);
  std::vector<std::thread> threads;
  for (int i = 0; i < 8; ++i)
    threads.emplace_back([&, i] {
      for (int k = 0; k < 200; ++k)
        for (int f = i; f < frames; f += 8) {
          const TAffine a = xsh->getPlacement(col, f);
          const TAffine &e = expected[f];
          if (a.a11 != e.a11 || a.a12 != e.a12 || a.a13 != e.a13 ||
              a.a21 != e.a21 || a.a22 != e.a22 || a.a23 != e.a23)
            ++wrong[i];
        }
    });
  for (std::thread &t : threads) t.join();
  for (int i = 0; i < 8; ++i) EXPECT_EQ(0, wrong[i]) << "thread " << i;
}
