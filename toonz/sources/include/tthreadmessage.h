#pragma once

#ifndef TTHREADMESSAGE_H
#define TTHREADMESSAGE_H

//! HOW TO USE: subclass TThread::Message (MyMessage, in example) defining what
//! to execute in onDeliver method and than, to send a message to be executed in
//! the main thread:
//  MyMessage().send();

#include <functional>
#include <utility>
#include <mutex>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

#include "tcommon.h"

//! Runs work on the main thread for the other threads (step 9b of
//! doc/nexttoonz_core_noqt.md). A program installs one at start-up
//! (TThread::setMainThreadDispatcher); the desktop's programs install theirs
//! in TThread::init() (TThread::setDispatcherInstaller), which queues the work
//! on the Qt event loop as the queued signals of TThread::Message did. Without one, work runs at once on the
//! thread that posts it.
class DVAPI TMainThreadDispatcher {
public:
  virtual ~TMainThreadDispatcher() {}

  //! Runs \p task on the main thread, later: never inside this call when it
  //! is made on another thread. Tasks posted by one thread run in the order
  //! they were posted.
  virtual void post(std::function<void()> task) = 0;

  //! Whether the calling thread is the one posted tasks run on.
  virtual bool isMainThread() const = 0;

  //! On the main thread: returns once \p done() is true, running posted
  //! tasks (and, with Qt, every other event) in the meantime, so that a wait
  //! does not freeze the program. \p done() is checked again after each of
  //! them; something must wake the wait when it becomes true: whatever makes
  //! it true posts a task afterwards (an empty one will do). With Qt, an
  //! event that makes it true is not enough by itself: the wait can go back
  //! to sleep after it until another event comes (known issue 47).
  virtual void waitUntil(const std::function<bool()> &done) = 0;

  //! On the main thread: runs \p task on it once \p msecs milliseconds have
  //! passed, as a single-shot timer would (step 17f: the sound column's
  //! check on Windows). By default, as post(): without a dispatcher, at once.
  virtual void postAfter(int msecs, std::function<void()> task) {
    (void)msecs;
    post(std::move(task));
  }
};

namespace TThread {

bool DVAPI isMainThread();

//! The dispatcher TThread::Message and the core post through; nullptr
//! puts back the default (run at once on the posting thread). Installed once,
//! at start-up, on the main thread.
void DVAPI setMainThreadDispatcher(TMainThreadDispatcher *dispatcher);
DVAPI TMainThreadDispatcher *mainThreadDispatcher();

// This class is used for communication between different threads. Calling the
// 'send' method in a thread, the user defined method 'onDeliver' is executed in
// the mainThread.
// using 'sendblocking', the calling thread will block until the main thread has
// executed the onDeliver function.
// WARNING!! the sendblocking method will cause a deadlock if used in a
// executable without main loop! (such as composer, cleanupper, etc.)
// NOTE: if the 'send' is called in the main thread, then onDeliver is executed
// immediately.
// Both go through the main thread dispatcher (above); without one installed
// onDeliver runs at once on the sending thread.

class DVAPI Message {
public:
  Message();
  virtual ~Message(){};
  virtual Message *clone() const = 0;
  virtual void onDeliver()       = 0;

  void send();
  void sendBlocking();
};

//! A recursive mutex: the thread that holds it may lock it again, and must
//! unlock it as many times. It was a QMutex built with QMutex::Recursive,
//! which Qt 6 no longer has; the C++ library's recursive mutex has the same
//! semantics. It is Lockable, so std::lock_guard and std::unique_lock accept
//! it as well as MutexLocker.
class Mutex final {
public:
  Mutex() = default;

  void lock() { m_mutex.lock(); }
  bool tryLock() { return m_mutex.try_lock(); }
  void unlock() { m_mutex.unlock(); }

  // The names the C++ library's lock types expect.
  bool try_lock() { return m_mutex.try_lock(); }

private:
  std::recursive_mutex m_mutex;

  Mutex(const Mutex &)            = delete;
  Mutex &operator=(const Mutex &) = delete;
};

//! Locks a Mutex for its lifetime, like the QMutexLocker it replaces: a null
//! mutex is accepted and does nothing, and unlock() and relock() release and
//! retake the lock inside the scope.
class MutexLocker final {
public:
  explicit MutexLocker(Mutex *mutex) : m_mutex(mutex) {
    if (m_mutex) {
      m_mutex->lock();
      m_locked = true;
    }
  }
  ~MutexLocker() { unlock(); }

  void unlock() {
    if (m_locked) {
      m_locked = false;
      m_mutex->unlock();
    }
  }
  void relock() {
    if (m_mutex && !m_locked) {
      m_mutex->lock();
      m_locked = true;
    }
  }
  Mutex *mutex() const { return m_mutex; }

private:
  Mutex *m_mutex;
  bool m_locked = false;

  MutexLocker(const MutexLocker &)            = delete;
  MutexLocker &operator=(const MutexLocker &) = delete;
};

//! A read-write lock a thread may take again (step 17d of
//! doc/nexttoonz_core_noqt.md): what QReadWriteLock(QReadWriteLock::Recursive)
//! was for ImageManager. The C++ library's shared_mutex cannot be taken again
//! by the thread that holds it. The rules kept from Qt 5:
//!  - a thread that holds the lock for reading may read-lock it again, at
//!    once, even while a writer waits (Qt counted readers per thread in
//!    recursive mode); others start reading only when no writer holds the
//!    lock or waits for it (writers go first);
//!  - a thread that holds the lock for writing may write-lock it again; it
//!    may also read-lock it, which counts as one more write lock (the one
//!    difference: Qt 5 waited for ever there; nothing relied on it);
//!  - a writer waits until no thread reads or writes; a thread that holds
//!    the lock for reading and asks to write waits for ever (as with Qt);
//!  - every lock is undone by one unlock(); when the last one goes, waiting
//!    writers are woken first, else all waiting readers.
//!
//! How "nothing relied on it" was checked (step 17h): the lock's one user
//! is ImageManager (a search of the sources for ReadWriteLock, ReadLocker and
//! WriteLocker). Its builders' lock is only ever write-locked. In each scope
//! that write-locks its table lock (bind, unbind, rebind, clear, invalidate,
//! setImage, getBuilder, isCached, isModified) the calls are: the builders
//! map's own operations; TImageCache (tnzcore, which cannot call back into
//! toonzlib); ImageBuilder::setImageInfo (static, fills a struct); and the
//! builders' invalidate() and destructors, which in every builder there is
//! (ImageBuilder, ImageLoader, ImageRasterizer, ImageFiller) only assign or
//! destroy members. None reaches a read lock. A new user, or a builder whose
//! invalidate() asks ImageManager for anything, must check this again.
class DVAPI ReadWriteLock final {
public:
  ReadWriteLock();
  ~ReadWriteLock();

  void lockForRead();
  void lockForWrite();
  void unlock();

private:
  struct Imp;
  Imp *m_imp;

  ReadWriteLock(const ReadWriteLock &)            = delete;
  ReadWriteLock &operator=(const ReadWriteLock &) = delete;
};

//! Holds a ReadWriteLock for reading for its lifetime (as QReadLocker).
class ReadLocker final {
public:
  explicit ReadLocker(ReadWriteLock *lock) : m_lock(lock) {
    m_lock->lockForRead();
  }
  ~ReadLocker() { m_lock->unlock(); }

private:
  ReadWriteLock *m_lock;
  ReadLocker(const ReadLocker &)            = delete;
  ReadLocker &operator=(const ReadLocker &) = delete;
};

//! Holds a ReadWriteLock for writing for its lifetime (as QWriteLocker).
class WriteLocker final {
public:
  explicit WriteLocker(ReadWriteLock *lock) : m_lock(lock) {
    m_lock->lockForWrite();
  }
  ~WriteLocker() { m_lock->unlock(); }

private:
  ReadWriteLock *m_lock;
  WriteLocker(const WriteLocker &)            = delete;
  WriteLocker &operator=(const WriteLocker &) = delete;
};

}  // namespace  TThread

//------------------------------------------------------------------------------
//------------------------------------------------------------------------------

#endif
