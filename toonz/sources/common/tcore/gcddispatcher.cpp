// The main thread dispatcher over Grand Central Dispatch
// (tgcddispatcher.h): step 19h of doc/nexttoonz_core_noqt.md. Apple only:
// elsewhere this file is empty.

#ifdef __APPLE__

#include "tgcddispatcher.h"

#include <CoreFoundation/CoreFoundation.h>
#include <dispatch/dispatch.h>
#include <pthread.h>

#include <deque>
#include <mutex>

namespace {

// The tasks are kept in a queue of our own, and each post() sends the main
// queue a block that runs the first of them. A wait can be entered from
// inside such a task (a render's start waits on the main thread), and the
// main queue does not run its blocks inside one another: the wait takes the
// tasks from our queue instead, in their order, and the blocks they leave
// behind find nothing to do.
class GcdDispatcher final : public TMainThreadDispatcher {
  std::mutex m_mutex;
  std::deque<std::function<void()>> m_tasks;

  bool runOne() {
    std::function<void()> task;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      if (m_tasks.empty()) return false;
      task = std::move(m_tasks.front());
      m_tasks.pop_front();
    }
    task();
    return true;
  }

  static void runFirst(void *self) {
    static_cast<GcdDispatcher *>(self)->runOne();
  }

  struct Delayed {
    GcdDispatcher *self;
    std::function<void()> task;
  };
  static void postDelayed(void *d) {
    Delayed *delayed = static_cast<Delayed *>(d);
    delayed->self->post(std::move(delayed->task));
    delete delayed;
  }

public:
  void post(std::function<void()> task) override {
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      m_tasks.push_back(std::move(task));
    }
    dispatch_async_f(dispatch_get_main_queue(), this, &runFirst);
    // a wait sleeping in the run loop inside one of the main queue's blocks
    // is not woken by the queue
    CFRunLoopWakeUp(CFRunLoopGetMain());
  }

  bool isMainThread() const override { return pthread_main_np() != 0; }

  void waitUntil(const std::function<bool()> &done) override {
    while (!done()) {
      if (runOne()) continue;
      // everything else the main thread does (touches, timers, drawing);
      // back after a source is handled or on a wake-up. The bound is for a
      // post() between the check above and the sleep.
      CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, true);
    }
  }

  void postAfter(int msecs, std::function<void()> task) override {
    dispatch_after_f(
        dispatch_time(DISPATCH_TIME_NOW, (int64_t)msecs * NSEC_PER_MSEC),
        dispatch_get_main_queue(), new Delayed{this, std::move(task)},
        &postDelayed);
  }
};

}  // namespace

TMainThreadDispatcher *TThread::gcdMainThreadDispatcher() {
  static GcdDispatcher *dispatcher = new GcdDispatcher;
  return dispatcher;
}

#endif  // __APPLE__
