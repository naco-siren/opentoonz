

#include "tthreadmessage.h"

#include <atomic>
#include <cassert>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

// The main thread dispatcher and TThread::Message, without Qt (step 9b of
// doc/nexttoonz_core_noqt.md). The Qt dispatcher, which TThread::init()
// installs on the desktop, is in tnzqt/threadmessage_qt.cpp.

namespace {

// The thread that runs the static initializers: the main thread, as
// QThread::currentThread() taken here was.
const std::thread::id mainThreadId = std::this_thread::get_id();

// Without a dispatcher: the work runs at once on the posting thread. A wait
// on the main thread wakes each time some work has run, and every few
// milliseconds in any case.
class ImmediateDispatcher final : public TMainThreadDispatcher {
  std::mutex m_mutex;
  std::condition_variable m_ran;

public:
  void post(std::function<void()> task) override {
    task();
    std::lock_guard<std::mutex> lock(m_mutex);
    m_ran.notify_all();
  }
  bool isMainThread() const override { return TThread::isMainThread(); }
  void waitUntil(const std::function<bool()> &done) override {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!done()) m_ran.wait_for(lock, std::chrono::milliseconds(5));
  }
};

ImmediateDispatcher immediateDispatcher;
std::atomic<TMainThreadDispatcher *> installed(nullptr);

}  // namespace

//------------------------------------------------------------------------------

bool TThread::isMainThread() {
  return std::this_thread::get_id() == mainThreadId;
}

void TThread::setMainThreadDispatcher(TMainThreadDispatcher *dispatcher) {
  installed = dispatcher;
}

TMainThreadDispatcher *TThread::mainThreadDispatcher() {
  TMainThreadDispatcher *dispatcher = installed;
  return dispatcher ? dispatcher : &immediateDispatcher;
}

//------------------------------------------------------------------------------

TThread::Message::Message() {}

//------------------------------------------------------------------------------

void TThread::Message::send() {
  TMainThreadDispatcher *dispatcher = mainThreadDispatcher();
  if (dispatcher->isMainThread()) {
    onDeliver();
    return;
  }
  // a copy, delivered and deleted on the main thread, as the queued signal
  // carried it
  std::shared_ptr<Message> msg(clone());
  dispatcher->post([msg] { msg->onDeliver(); });
}

//------------------------------------------------------------------------------

void TThread::Message::sendBlocking() {
  TMainThreadDispatcher *dispatcher = mainThreadDispatcher();
  if (dispatcher->isMainThread()) {
    onDeliver();
    return;
  }
  // as Qt::BlockingQueuedConnection: queued on the main thread, and this
  // thread waits until it has been delivered
  std::shared_ptr<Message> msg(clone());
  auto delivered = std::make_shared<std::promise<void>>();
  std::future<void> done = delivered->get_future();
  dispatcher->post([msg, delivered] {
    try {
      msg->onDeliver();
    } catch (...) {
      delivered->set_value();  // the sender goes on; the main thread sees it
      throw;
    }
    delivered->set_value();
  });
  done.wait();
}

//------------------------------------------------------------------------------
// TThread::ReadWriteLock (step 17d): QReadWriteLock's recursive mode, as Qt
// 5.15 implements it (qreadwritelock.cpp, QReadWriteLockPrivate with
// recursive set), on the C++ library.

struct TThread::ReadWriteLock::Imp {
  std::mutex mutex;
  std::condition_variable readerCond, writerCond;
  int readerCount = 0;  // read locks held, all threads, recursions included
  int writerCount = 0;  // write locks held by the writer, recursions included
  int waitingReaders = 0, waitingWriters = 0;
  std::thread::id writer;                  // valid while writerCount > 0
  std::map<std::thread::id, int> readers;  // read locks per thread
};

TThread::ReadWriteLock::ReadWriteLock() : m_imp(new Imp) {}

TThread::ReadWriteLock::~ReadWriteLock() { delete m_imp; }

void TThread::ReadWriteLock::lockForRead() {
  std::unique_lock<std::mutex> lock(m_imp->mutex);
  const std::thread::id self = std::this_thread::get_id();
  if (m_imp->writerCount && m_imp->writer == self) {
    ++m_imp->writerCount;  // the writer reads: one more write lock
    return;
  }
  auto it = m_imp->readers.find(self);
  if (it != m_imp->readers.end()) {
    ++it->second;  // again, at once, even with a writer waiting
    ++m_imp->readerCount;
    return;
  }
  while (m_imp->writerCount || m_imp->waitingWriters) {
    ++m_imp->waitingReaders;
    m_imp->readerCond.wait(lock);
    --m_imp->waitingReaders;
  }
  m_imp->readers[self] = 1;
  ++m_imp->readerCount;
}

void TThread::ReadWriteLock::lockForWrite() {
  std::unique_lock<std::mutex> lock(m_imp->mutex);
  const std::thread::id self = std::this_thread::get_id();
  if (m_imp->writerCount && m_imp->writer == self) {
    ++m_imp->writerCount;
    return;
  }
  while (m_imp->readerCount || m_imp->writerCount) {
    ++m_imp->waitingWriters;
    m_imp->writerCond.wait(lock);
    --m_imp->waitingWriters;
  }
  m_imp->writer      = self;
  m_imp->writerCount = 1;
}

void TThread::ReadWriteLock::unlock() {
  std::unique_lock<std::mutex> lock(m_imp->mutex);
  const std::thread::id self = std::this_thread::get_id();
  if (m_imp->writerCount && m_imp->writer == self) {
    if (--m_imp->writerCount) return;
    m_imp->writer = std::thread::id();
  } else {
    auto it = m_imp->readers.find(self);
    assert(it != m_imp->readers.end() && "unlock() of a lock not held");
    if (it == m_imp->readers.end()) return;
    --m_imp->readerCount;
    if (--it->second) return;
    m_imp->readers.erase(it);
    if (m_imp->readerCount) return;
  }
  if (m_imp->waitingWriters)
    m_imp->writerCond.notify_one();
  else if (m_imp->waitingReaders)
    m_imp->readerCond.notify_all();
}
