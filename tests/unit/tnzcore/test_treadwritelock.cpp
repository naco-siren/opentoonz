// TThread::ReadWriteLock, the read-write lock a thread may take again (step
// 17d of doc/nexttoonz_core_noqt.md), which replaces ImageManager's
// QReadWriteLock(Recursive): the rules of Qt 5 it keeps (tthreadmessage.h),
// in the scenarios of rwlock_scenarios.h (test_treadwritelock_qt.cpp runs
// them on Qt's lock too), and many threads at once. Run in the sanitizer
// builds, ThreadSanitizer included.

#include <gtest/gtest.h>

#include "tthreadmessage.h"

#include "rwlock_scenarios.h"

#include <atomic>
#include <random>
#include <thread>
#include <vector>

using namespace rwlock_scenarios;

TEST(ReadWriteLock, ReadAgainWhileAWriterWaits) {
  TThread::ReadWriteLock lock;
  EXPECT_EQ(readAgainWhileAWriterWaits(lock),
            "read again;writer waits;writer waits;writer done");
}

TEST(ReadWriteLock, WritersGoFirst) {
  TThread::ReadWriteLock lock;
  EXPECT_EQ(writersGoFirst(lock), "new reader waits;all done");
}

TEST(ReadWriteLock, TheWriterTakesItAgain) {
  TThread::ReadWriteLock lock;
  EXPECT_EQ(writerTakesItAgain(lock), "reader waits at 1;reader in at 0");
}

// Where TThread::ReadWriteLock differs from Qt's: the writer may also
// read-lock it, which counts as one more write lock (Qt's waits for ever;
// nothing relied on either).
//
// How "nothing relied on it" was checked (step 17h): the lock's one user
// is ImageManager (a search of the sources for ReadWriteLock, ReadLocker and
// WriteLocker). Its builders' lock is only ever write-locked. In each scope
// that write-locks its table lock (bind, unbind, rebind, clear, invalidate,
// setImage, getBuilder, isCached, isModified) the calls are: the builders
// map's own operations; TImageCache (tnzcore, which cannot call back into
// toonzlib); ImageBuilder::setImageInfo (static, fills a struct); and the
// builders' invalidate() and destructors, which in every builder there is
// (ImageBuilder, ImageLoader, ImageRasterizer, ImageFiller) only assign or
// destroy members. None reaches a read lock. A new user, or a builder whose
// invalidate() asks ImageManager for anything, must check this again.
TEST(ReadWriteLock, TheWriterMayRead) {
  TThread::ReadWriteLock lock;
  lock.lockForWrite();
  lock.lockForRead();
  auto reader = std::async(std::launch::async, [&] {
    lock.lockForRead();
    lock.unlock();
  });
  lock.unlock();
  EXPECT_FALSE(within(reader));  // still written
  lock.unlock();
  reader.wait();
}

TEST(ReadWriteLock, ReadersTogether) {
  TThread::ReadWriteLock lock;
  EXPECT_EQ(readersTogether(lock), "together");
}

TEST(ReadWriteLock, ReadOneWriteAnother) {
  TThread::ReadWriteLock table, a, b;
  EXPECT_EQ(readOneWriteAnother(table, a, b), "both built at once");
}

// Many threads read and write, now and then again inside: no writer ever
// meets another thread inside, readers meet no writer, and nothing hangs.
TEST(ReadWriteLock, ManyThreads) {
  TThread::ReadWriteLock lock;
  std::atomic<int> readersIn(0), writersIn(0), bad(0);
  long long shared = 0, writes = 0;
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t)
    threads.emplace_back([&, t] {
      std::mt19937 random(t);
      for (int i = 0; i < 2000; ++i) {
        const int what = random() % 10;
        if (what < 7) {
          TThread::ReadLocker r(&lock);
          ++readersIn;
          if (writersIn) ++bad;
          volatile long long seen = shared;
          (void)seen;
          if (what == 0) {
            TThread::ReadLocker again(&lock);  // read again
            if (writersIn) ++bad;
          }
          --readersIn;
        } else {
          TThread::WriteLocker w(&lock);
          if (++writersIn != 1 || readersIn) ++bad;
          ++shared;
          if (what == 9) {
            TThread::WriteLocker again(&lock);  // write again
            TThread::ReadLocker andRead(&lock);  // and read
            ++shared;
          }
          ++writes;
          --writersIn;
        }
      }
    });
  for (std::thread &th : threads) th.join();
  EXPECT_EQ(bad, 0);
  EXPECT_GE(shared, writes);
}
