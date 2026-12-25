// The main thread dispatcher over Grand Central Dispatch
// (tgcddispatcher.h, step 19h of doc/nexttoonz_core_noqt.md): the iPad's,
// the same code here on macOS and in the iPad simulator. Apple only.

#include <gtest/gtest.h>

#ifdef __APPLE__

#include "tgcddispatcher.h"

#include <atomic>
#include <chrono>
#include <thread>
#include <vector>

namespace {
TMainThreadDispatcher *gcd() { return TThread::gcdMainThreadDispatcher(); }
}  // namespace

TEST(GcdDispatcher, KnowsTheMainThread) {
  EXPECT_TRUE(gcd()->isMainThread());
  bool other = true;
  std::thread([&] { other = gcd()->isMainThread(); }).join();
  EXPECT_FALSE(other);
}

TEST(GcdDispatcher, PostedWorkRunsOnTheMainThreadInOrder) {
  std::vector<int> ran;
  std::atomic<bool> onMain{true};
  std::thread poster([&] {
    for (int i = 0; i < 1000; ++i)
      gcd()->post([&, i] {
        if (!gcd()->isMainThread()) onMain = false;
        ran.push_back(i);
      });
  });
  gcd()->waitUntil([&] { return ran.size() == 1000; });
  poster.join();
  EXPECT_TRUE(onMain);
  for (int i = 0; i < 1000; ++i) ASSERT_EQ(ran[i], i);
}

TEST(GcdDispatcher, APostOnTheMainThreadRunsLater) {
  bool ran = false;
  gcd()->post([&] { ran = true; });
  EXPECT_FALSE(ran);
  gcd()->waitUntil([&] { return ran; });
  EXPECT_TRUE(ran);
}

// A wait inside a posted task, as a render's start makes: the work posted
// in the meantime still runs.
TEST(GcdDispatcher, AWaitInsideATaskRunsTheOthers) {
  bool inner = false, outer = false;
  gcd()->post([&] {
    std::thread t([&] { gcd()->post([&] { inner = true; }); });
    gcd()->waitUntil([&] { return inner; });
    t.join();
    outer = true;
  });
  gcd()->waitUntil([&] { return outer; });
  EXPECT_TRUE(inner);
}

TEST(GcdDispatcher, AWaitEndsWhenAnotherThreadSaysSo) {
  std::atomic<bool> done{false};
  std::thread t([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    done = true;
    gcd()->post([] {});
  });
  gcd()->waitUntil([&] { return done.load(); });
  t.join();
  EXPECT_TRUE(done);
}

TEST(GcdDispatcher, PostAfterWaits) {
  const auto start = std::chrono::steady_clock::now();
  bool ran         = false;
  gcd()->postAfter(60, [&] { ran = gcd()->isMainThread(); });
  gcd()->waitUntil([&] { return ran; });
  EXPECT_GE(std::chrono::steady_clock::now() - start,
            std::chrono::milliseconds(59));
}

#endif  // __APPLE__
