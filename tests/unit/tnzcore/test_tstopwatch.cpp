// TStopWatch, the stop watches tcomposer prints the times of.

#include "tstopwatch.h"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

// Known issue 38: several render threads start and stop the same global stop
// watch (RenderTask::run the one of index 8). Its flags and times were a
// data race, which ThreadSanitizer reports; they are behind a lock now. What
// the times add up to with several threads is still as before: the first
// start of an interval counts, and the first stop ends it.
TEST(TStopWatch, AGlobalOneIsStartedAndStoppedByManyThreads) {
  TStopWatch &watch = TStopWatch::global(9);
  watch.reset();
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t)
    threads.emplace_back([&watch] {
      for (int i = 0; i < 2000; ++i) {
        watch.start();
        (void)watch.getTotalTime();
        watch.stop();
      }
    });
  for (std::thread &thread : threads) thread.join();
  const TUINT32 total = watch.getTotalTime();
  EXPECT_EQ(total, watch.getTotalTime());  // stopped: it does not run on
  watch.reset();
  EXPECT_EQ(0u, watch.getTotalTime());
}
