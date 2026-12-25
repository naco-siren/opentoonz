// How ImageManager's two locks behave (step 17a of
// doc/nexttoonz_core_noqt.md, for 17d, which replaces the two
// QReadWriteLock(Recursive) with the core's own lock): what the code relies
// on, pinned before the change and run in the sanitizer builds too.
//
// - getImage() holds the table's read lock while it builds, and builders
//   ask the manager for other images inside build() (imagebuilders.cpp):
//   the read lock is taken again by the same thread, also while another
//   thread is waiting to write (bind) - a lock that queued the second read
//   behind that writer would deadlock here;
// - so images of different ids are built at the same time;
// - one image asked for by many threads at once is built once;
// - a builder may ask for its own image's info inside build(): the
//   building lock is taken again by the same thread.
//
// A case that would hang fails after a timeout instead.

#include <gtest/gtest.h>

#include "timage.h"
#include "timagecache.h"
#include "trasterimage.h"
#include "toonz/imagemanager.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {

using namespace std::chrono_literals;

class Builder final : public ImageBuilder {
public:
  std::function<void()> m_during;
  std::atomic<int> m_builds{0};

  bool getInfo(TImageInfo &info, int, void *) override {
    info.m_lx = info.m_ly = 4;
    info.m_valid          = true;
    return true;
  }
  TImageP build(int, void *) override {
    ++m_builds;
    if (m_during) m_during();
    TImageP img(new TRasterImage(TRaster32P(4, 4)));
    setImageInfo(m_info, img.getPointer());  // as the real builders do
    return img;
  }
};

// Runs f on its own thread; false if it did not finish in time (the thread
// is then left behind, detached: the test has failed anyway).
bool finishes(std::function<void()> f, std::chrono::seconds limit = 10s) {
  auto task = std::make_shared<std::packaged_task<void()>>(std::move(f));
  std::future<void> done = task->get_future();
  std::thread([task] { (*task)(); }).detach();
  return done.wait_for(limit) == std::future_status::ready;
}

// The image cache is made on first use, which must not happen on two
// threads at once (TImageCache's constructor asserts it runs once): the
// program makes it early, so do the tests.
ImageManager *manager() {
  TImageCache::instance();
  return ImageManager::instance();
}

struct Ids {
  std::vector<std::string> ids;
  std::string make(const std::string &name) {
    ids.push_back("test_image_manager_locks:" + name);
    return ids.back();
  }
  ~Ids() {
    for (const std::string &id : ids) ImageManager::instance()->unbind(id);
  }
};

}  // namespace

TEST(ImageManagerLocks, ABuilderAsksForAnotherImage) {
  Ids ids;
  ImageManager *im = manager();
  const std::string a = ids.make("a"), b = ids.make("b");
  Builder *ba = new Builder, *bb = new Builder;
  im->bind(a, ba);
  im->bind(b, bb);
  ba->m_during = [&] {
    EXPECT_TRUE(im->getImage(b, ImageManager::dontPutInCache, nullptr));
  };
  ASSERT_TRUE(finishes(
      [&] { im->getImage(a, ImageManager::dontPutInCache, nullptr); }));
  EXPECT_EQ(ba->m_builds, 1);
  EXPECT_EQ(bb->m_builds, 1);
}

// The nested read comes while another thread waits to bind (write).
TEST(ImageManagerLocks, ABuilderAsksForAnotherImageWhileAWriterWaits) {
  Ids ids;
  ImageManager *im = manager();
  const std::string a = ids.make("a"), b = ids.make("b"), c = ids.make("c");
  Builder *ba = new Builder, *bb = new Builder;
  im->bind(a, ba);
  im->bind(b, bb);
  std::promise<void> inBuild;
  std::thread writer;
  ba->m_during = [&] {
    inBuild.set_value();
    // let the writer queue up behind this thread's read lock
    std::this_thread::sleep_for(200ms);
    EXPECT_TRUE(im->getImage(b, ImageManager::dontPutInCache, nullptr));
  };
  writer = std::thread([&] {
    inBuild.get_future().wait();
    im->bind(c, new Builder);
  });
  const bool done = finishes(
      [&] { im->getImage(a, ImageManager::dontPutInCache, nullptr); });
  if (!done) {
    writer.detach();
    FAIL() << "the nested read waited behind the writer";
  }
  writer.join();
  EXPECT_TRUE(im->isBound(c));
}

// Two builds of different images meet: each waits until the other has
// started, which only happens if both run at once.
TEST(ImageManagerLocks, DifferentImagesAreBuiltAtTheSameTime) {
  Ids ids;
  ImageManager *im = manager();
  const std::string a = ids.make("a"), b = ids.make("b");
  Builder *ba = new Builder, *bb = new Builder;
  im->bind(a, ba);
  im->bind(b, bb);
  std::mutex m;
  std::condition_variable cv;
  int started   = 0;
  bool together = true;
  auto meet     = [&] {
    std::unique_lock<std::mutex> lock(m);
    ++started;
    cv.notify_all();
    if (!cv.wait_for(lock, 5s, [&] { return started == 2; })) together = false;
  };
  ba->m_during = meet;
  bb->m_during = meet;
  ASSERT_TRUE(finishes([&] {
    std::thread t1(
        [&] { im->getImage(a, ImageManager::dontPutInCache, nullptr); });
    std::thread t2(
        [&] { im->getImage(b, ImageManager::dontPutInCache, nullptr); });
    t1.join();
    t2.join();
  }, 20s));
  EXPECT_TRUE(together);
}

TEST(ImageManagerLocks, OneImageAskedByManyThreadsIsBuiltOnce) {
  Ids ids;
  ImageManager *im = manager();
  const std::string a = ids.make("a");
  Builder *ba         = new Builder;
  im->bind(a, ba);
  ba->m_during = [] { std::this_thread::sleep_for(50ms); };
  const bool cacheWasEnabled = TImageCache::instance()->isEnabled();
  TImageCache::instance()->setEnabled(true);
  ASSERT_TRUE(finishes([&] {
    std::vector<std::thread> threads;
    for (int i = 0; i < 8; ++i)
      threads.emplace_back([&] {
        for (int j = 0; j < 20; ++j)
          EXPECT_TRUE(im->getImage(a, ImageManager::none, nullptr));
      });
    for (std::thread &t : threads) t.join();
  }, 30s));
  TImageCache::instance()->setEnabled(cacheWasEnabled);
  EXPECT_EQ(ba->m_builds, 1);
  EXPECT_TRUE(im->invalidate(a));
}

// The builder asks for its own image's info while it builds: the same
// thread takes the building lock again. (Writing the table, bind() and the
// like, from inside build() is not possible: a thread holding the read lock
// cannot take the write lock, with Qt's lock too.)
TEST(ImageManagerLocks, ABuilderAsksForItsOwnInfo) {
  Ids ids;
  ImageManager *im = manager();
  const std::string a = ids.make("a");
  Builder *ba         = new Builder;
  im->bind(a, ba);
  ba->m_during = [&] {
    TImageInfo *info = im->getInfo(a, ImageManager::none, nullptr);
    EXPECT_TRUE(info && info->m_lx == 4);
  };
  ASSERT_TRUE(finishes(
      [&] { im->getImage(a, ImageManager::dontPutInCache, nullptr); }));
  EXPECT_EQ(ba->m_builds, 1);
}
