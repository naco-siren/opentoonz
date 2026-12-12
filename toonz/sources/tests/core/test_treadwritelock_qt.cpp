// The scenarios of test_treadwritelock.cpp on Qt's QReadWriteLock in
// recursive mode, the lock TThread::ReadWriteLock replaces (step 17d of
// doc/nexttoonz_core_noqt.md): both give the same results.

#include <gtest/gtest.h>

#include "tthreadmessage.h"

#include "rwlock_scenarios.h"

#include <QReadWriteLock>

using namespace rwlock_scenarios;

namespace {

struct QtLock {
  QReadWriteLock lock{QReadWriteLock::Recursive};
  void lockForRead() { lock.lockForRead(); }
  void lockForWrite() { lock.lockForWrite(); }
  void unlock() { lock.unlock(); }
};

}  // namespace

TEST(ReadWriteLockAsQt, ReadAgainWhileAWriterWaits) {
  QtLock q;
  TThread::ReadWriteLock t;
  EXPECT_EQ(readAgainWhileAWriterWaits(t), readAgainWhileAWriterWaits(q));
}

TEST(ReadWriteLockAsQt, WritersGoFirst) {
  QtLock q;
  TThread::ReadWriteLock t;
  EXPECT_EQ(writersGoFirst(t), writersGoFirst(q));
}

TEST(ReadWriteLockAsQt, TheWriterTakesItAgain) {
  QtLock q;
  TThread::ReadWriteLock t;
  EXPECT_EQ(writerTakesItAgain(t), writerTakesItAgain(q));
}

TEST(ReadWriteLockAsQt, ReadersTogether) {
  QtLock q;
  TThread::ReadWriteLock t;
  EXPECT_EQ(readersTogether(t), readersTogether(q));
}

TEST(ReadWriteLockAsQt, ReadOneWriteAnother) {
  QtLock q1, q2, q3;
  TThread::ReadWriteLock t1, t2, t3;
  EXPECT_EQ(readOneWriteAnother(t1, t2, t3), readOneWriteAnother(q1, q2, q3));
}
