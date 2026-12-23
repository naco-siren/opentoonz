// The ports connected to an fx (TFx::getOutputConnection): the trees of fxs
// that the frames of a render are made of connect to the scene's own fxs, and
// the render's threads drop theirs while the main thread drops others (known
// issue 142).

#include <gtest/gtest.h>

#include "tfx.h"
#include "trasterfx.h"

#include <atomic>
#include <thread>
#include <vector>

TEST(FxConnections, SeveralThreadsConnectToOneFx) {
  TRasterFxP shared = TFx::create("STD_blurFx");
  ASSERT_TRUE(shared);
  TRasterFxPort kept;
  kept.setFx(shared.getPointer());

  std::atomic<bool> go(false);
  std::vector<std::thread> threads;
  for (int t = 0; t < 4; ++t)
    threads.emplace_back([&] {
      while (!go) std::this_thread::yield();
      for (int i = 0; i < 2000; ++i) {
        TRasterFxPort ports[8];
        for (TRasterFxPort &port : ports) port.setFx(shared.getPointer());
      }
    });
  go = true;
  for (std::thread &thread : threads) thread.join();

  ASSERT_EQ(shared->getOutputConnectionCount(), 1);
  EXPECT_EQ(shared->getOutputConnection(0), &kept);
}
