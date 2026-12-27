#include "tparallel.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>

namespace {

const int kMostThreads = 8;
// Fewer pixels than this are done before another thread has woken up
const std::int64_t kFewPixels = 1 << 16;

std::atomic<int> s_threadCount(0);
thread_local bool t_isWorking = false;

struct Job {
  const int count;
  // The caller's, who waits until all are done: nobody calls it later
  const std::function<void(int)> &work;
  std::atomic<int> next{0};
  std::mutex mutex;
  std::condition_variable allDone;
  int done = 0;
  std::exception_ptr error;

  Job(int count, const std::function<void(int)> &work)
      : count(count), work(work) {}

  bool isTaken() const { return next.load() >= count; }

  void help() {
    int mine = 0;
    std::exception_ptr thrown;
    t_isWorking = true;
    for (int i; (i = next.fetch_add(1)) < count; ++mine) {
      try {
        work(i);
      } catch (...) {
        if (!thrown) thrown = std::current_exception();
      }
    }
    t_isWorking = false;
    if (!mine) return;
    std::lock_guard<std::mutex> lock(mutex);
    if (thrown && !error) error = thrown;
    if ((done += mine) == count) allDone.notify_all();
  }
};

// Never destroyed: its threads wait for work until the process ends.
class Pool {
  std::mutex m_mutex;
  std::condition_variable m_isWork;
  std::deque<std::shared_ptr<Job>> m_jobs;
  int m_threads = 0;

  void run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    for (;;) {
      while (!m_jobs.empty() && m_jobs.front()->isTaken()) m_jobs.pop_front();
      if (m_jobs.empty()) {
        m_isWork.wait(lock);
        continue;
      }
      const std::shared_ptr<Job> job = m_jobs.front();
      lock.unlock();
      job->help();
      lock.lock();
    }
  }

public:
  void add(const std::shared_ptr<Job> &job, int threads) {
    std::lock_guard<std::mutex> lock(m_mutex);
    for (; m_threads < threads; ++m_threads)
      std::thread([this] { run(); }).detach();
    m_jobs.push_back(job);
    m_isWork.notify_all();
  }
  void remove(const std::shared_ptr<Job> &job) {
    std::lock_guard<std::mutex> lock(m_mutex);
    const auto it = std::find(m_jobs.begin(), m_jobs.end(), job);
    if (it != m_jobs.end()) m_jobs.erase(it);
  }
  static Pool &instance() {
    static Pool *pool = new Pool;
    return *pool;
  }
};

int defaultThreadCount() {
  static const int count = [] {
    if (const char *value = std::getenv("NEXTTOONZ_THREADS"))
      if (const int asked = std::atoi(value)) return std::max(asked, 1);
    const int processors = std::thread::hardware_concurrency();
    return std::min(std::max(processors, 1), kMostThreads);
  }();
  return count;
}

}  // namespace

//-----------------------------------------------------------------------------

int TParallel::threadCount() {
  const int count = s_threadCount.load();
  return count > 0 ? count : defaultThreadCount();
}

void TParallel::setThreadCount(int count) { s_threadCount.store(count); }

void TParallel::forEach(int count, const std::function<void(int)> &work) {
  const int threads = std::min(threadCount(), count);
  if (threads <= 1 || t_isWorking) {
    for (int i = 0; i < count; ++i) work(i);
    return;
  }
  const auto job = std::make_shared<Job>(count, work);
  Pool &pool     = Pool::instance();
  pool.add(job, threads - 1);
  job->help();
  pool.remove(job);
  std::unique_lock<std::mutex> lock(job->mutex);
  job->allDone.wait(lock, [&] { return job->done == count; });
  if (job->error) std::rethrow_exception(job->error);
}

void TParallel::workAlone() { t_isWorking = true; }

void TParallel::forRows(int from, int to, int rowLength,
                        const std::function<void(int, int)> &work) {
  const int rows = to - from;
  if (rows <= 0) return;
  // some more bands than threads, for they do not all take the same time
  const int bands = std::min(rows, 4 * threadCount());
  if (threadCount() <= 1 || t_isWorking ||
      (std::int64_t)rows * rowLength < kFewPixels) {
    work(from, to);
    return;
  }
  forEach(bands, [&](int i) {
    work(from + (int)((std::int64_t)rows * i / bands),
         from + (int)((std::int64_t)rows * (i + 1) / bands));
  });
}
