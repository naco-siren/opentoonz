#pragma once

// The scenarios of test_treadwritelock.cpp, for any lock with lockForRead(),
// lockForWrite() and unlock(): run on TThread::ReadWriteLock there, and on
// QReadWriteLock(QReadWriteLock::Recursive) in test_treadwritelock_qt.cpp,
// whose results must be the same (step 17d of doc/nexttoonz_core_noqt.md).
// Each returns what happened, in order; "blocked" is a lock that did not come
// within the wait (ms), then came after the other thread let go.

#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <thread>

namespace rwlock_scenarios {

using namespace std::chrono_literals;
const auto shortWait = 300ms;

// Whether what runs on another thread finished within the short wait.
inline bool within(std::future<void> &f) {
  return f.wait_for(shortWait) == std::future_status::ready;
}

// A thread reading may read again, also while another thread waits to
// write; the writer gets the lock when the reader lets go of all.
template <class Lock>
std::string readAgainWhileAWriterWaits(Lock &lock) {
  std::string log;
  lock.lockForRead();
  std::atomic<bool> wrote(false);
  std::promise<void> started;
  auto writer = std::async(std::launch::async, [&] {
    started.set_value();
    lock.lockForWrite();
    wrote = true;
    lock.unlock();
  });
  started.get_future().wait();
  std::this_thread::sleep_for(100ms);  // the writer waits by now
  lock.lockForRead();  // must not wait behind the writer
  log += "read again;";
  log += wrote ? "writer in;" : "writer waits;";
  lock.unlock();
  log += wrote ? "writer in;" : "writer waits;";
  lock.unlock();
  writer.wait();
  log += wrote ? "writer done" : "writer missing";
  return log;
}

// Another thread does not start reading while a writer waits (writers first).
template <class Lock>
std::string writersGoFirst(Lock &lock) {
  std::string log;
  lock.lockForRead();
  std::promise<void> started;
  auto writer = std::async(std::launch::async, [&] {
    started.set_value();
    lock.lockForWrite();
    lock.unlock();
  });
  started.get_future().wait();
  std::this_thread::sleep_for(100ms);
  auto reader = std::async(std::launch::async, [&] {
    lock.lockForRead();
    lock.unlock();
  });
  log += within(reader) ? "new reader in;" : "new reader waits;";
  lock.unlock();
  writer.wait();
  reader.wait();
  log += "all done";
  return log;
}

// The writer may write again; others wait until it lets go of all.
template <class Lock>
std::string writerTakesItAgain(Lock &lock) {
  std::string log;
  lock.lockForWrite();
  lock.lockForWrite();
  lock.lockForWrite();
  auto reader = std::async(std::launch::async, [&] {
    lock.lockForRead();
    lock.unlock();
  });
  lock.unlock();
  lock.unlock();
  log += within(reader) ? "reader in at 1;" : "reader waits at 1;";
  lock.unlock();
  reader.wait();
  log += "reader in at 0";
  return log;
}

// Two readers hold it at once.
template <class Lock>
std::string readersTogether(Lock &lock) {
  lock.lockForRead();
  auto other = std::async(std::launch::async, [&] {
    lock.lockForRead();
    lock.unlock();
  });
  std::string log = within(other) ? "together" : "one after the other";
  lock.unlock();
  other.wait();
  return log;
}

// A reader of one lock writes another (ImageManager: the table read-locked,
// the builder's lock written) while a second thread does the same.
template <class Lock>
std::string readOneWriteAnother(Lock &table, Lock &builderA, Lock &builderB) {
  std::promise<void> aIn, bIn;
  auto a = std::async(std::launch::async, [&] {
    table.lockForRead();
    builderA.lockForWrite();
    aIn.set_value();
    std::this_thread::sleep_for(100ms);
    builderA.unlock();
    table.unlock();
  });
  auto b = std::async(std::launch::async, [&] {
    table.lockForRead();
    builderB.lockForWrite();
    bIn.set_value();
    std::this_thread::sleep_for(100ms);
    builderB.unlock();
    table.unlock();
  });
  auto fa = aIn.get_future(), fb = bIn.get_future();
  const bool both = fa.wait_for(shortWait) == std::future_status::ready &&
                    fb.wait_for(shortWait) == std::future_status::ready;
  a.wait();
  b.wait();
  return both ? "both built at once" : "one after the other";
}

}  // namespace rwlock_scenarios
