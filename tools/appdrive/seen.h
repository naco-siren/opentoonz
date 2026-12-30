// How long it takes until an event shows on the screen, the same way for the
// Qt application (driver.mm) and the native one (native_driver.mm): a small
// part of the program's own window is asked for from the window server, again
// and again, until it is another. That is the picture the server puts the next
// screen together from; the display shows it at its next refresh.
#pragma once

#import <AppKit/AppKit.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

struct Seen {
  // What the program does for step i: 0 to \p steps - 1; -1: before, -2: after
  std::function<void(int)> act;
  // Where step i can be seen, in points from the top left of the main screen
  std::function<CGRect(int)> where;
  std::string what;
  NSWindow *window = nil;
  // The view is dragged, for each step farther: a picture says which it is of.
  // Step 0 is where it was.
  bool isPan = false;
  // Or each step is another picture for another reason: that says it as well
  bool isEachAnother = false;

  static double now() { return NSProcessInfo.processInfo.systemUptime; }

  // A number for the pixels there; a program may look at its own window
  static uint64_t look(uint32_t window, CGRect where) {
    typedef CGImageRef (*Create)(CGRect, uint32_t, uint32_t, uint32_t);
    static Create create = (Create)dlsym(RTLD_DEFAULT, "CGWindowListCreateImage");
    CGImageRef image     = create ? create(where, 8, window, 1 | 16) : nullptr;
    if (!image) return 0;
    CFDataRef data   = CGDataProviderCopyData(CGImageGetDataProvider(image));
    const uint8_t *p = CFDataGetBytePtr(data);
    const size_t row = CGImageGetBytesPerRow(image), width = CGImageGetWidth(image) * 4;
    uint64_t h = 1469598103934665603ull;
    for (size_t y = 0; y < CGImageGetHeight(image); ++y)
      for (size_t x = 0; x < width; ++x) h = (h ^ p[y * row + x]) * 1099511628211ull;
    CFRelease(data);
    CGImageRelease(image);
    return h;
  }

  // One step at a time, each once the one before is seen; then all of them, one
  // every 8 ms. What comes out is printed.
  void measure(int steps, std::function<void()> done) {
    m_steps = steps, m_done = done;
    m_window                  = (uint32_t)window.windowNumber;
    window.ignoresMouseEvents = YES;
    window.level              = NSFloatingWindowLevel;
    [window orderFrontRegardless];
    after(1, [this] {
      act(-1);
      after(0.5, [this] { apart(0); });
    });
  }

private:
  int m_steps = 0;
  uint32_t m_window;
  std::function<void()> m_done;
  std::vector<double> m_apart, m_looks, m_stream;
  std::map<uint64_t, int> m_places;
  int m_missed = 0;

  static void after(double seconds, std::function<void()> f) {
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, int64_t(seconds * 1e9)),
                   dispatch_get_main_queue(), ^{
                     f();
                   });
  }
  static double at(std::vector<double> v, double part) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[std::min(v.size() - 1, size_t(part * v.size()))];
  }

  void apart(int i) {
    if (i >= m_steps) {
      if (isPan) act(0);
      return after(0.3, [this] { stream(); });
    }
    const CGRect r        = where(i);
    const uint64_t before = look(m_window, r);
    const double start    = now();
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^{
      double seen = 0;
      while (!seen && now() - start < 1) {
        const double from  = now();
        const uint64_t now_ = look(m_window, r);
        m_looks.push_back(1000 * (now() - from));
        if (now_ != before) seen = 0.5 * (from + now());
      }
      dispatch_async(dispatch_get_main_queue(), ^{
        if (seen)
          m_apart.push_back(1000 * (seen - start));
        else
          ++m_missed;
        // (not in step with the screen)
        after(0.1 + 0.001 * (i * 7 % 17), [=] {
          if (isPan || isEachAnother) m_places[look(m_window, where(i))] = i;
          apart(i + 1);
        });
      });
    });
    act(i);
  }

  void stream() {
    auto times  = std::make_shared<std::vector<double>>(m_steps, 0.);
    auto isOver = std::make_shared<std::atomic<bool>>(false);
    auto shown  = std::make_shared<std::vector<std::pair<double, uint64_t>>>();
    const CGRect r = where(m_steps / 2);
    if (!isPan) act(-2), act(-1);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INTERACTIVE, 0), ^{
      while (!*isOver) {
        const double from = now();
        const uint64_t h  = look(m_window, r);
        if (shown->empty() || shown->back().second != h)
          shown->push_back({0.5 * (from + now()), h});
      }
      dispatch_async(dispatch_get_main_queue(), ^{
        finish(*times, *shown);
      });
    });
    __block int i = 0;
    [NSTimer scheduledTimerWithTimeInterval:0.008
                                    repeats:YES
                                      block:^(NSTimer *timer) {
                                        if (i >= m_steps) {
                                          [timer invalidate];
                                          after(0.5, [=] { *isOver = true; });
                                          return;
                                        }
                                        (*times)[i] = now();
                                        act(i++);
                                      }];
  }

  void finish(const std::vector<double> &times,
              const std::vector<std::pair<double, uint64_t>> &shown) {
    act(-2);
    for (const auto &s : shown) {
      const auto place = m_places.find(s.second);
      if (place == m_places.end()) continue;
      const double sent = times[place->second];
      if (sent && sent < s.first) m_stream.push_back(1000 * (s.first - sent));
    }
    int during = 0;
    for (const auto &s : shown) during += s.first >= times.front() && s.first <= times.back();
    fprintf(stderr,
            "driver: %s: until it is seen, one at a time %.1f ms (9 of 10 below %.1f; %zu steps, %d not "
            "seen); one every 8 ms %.1f ms (9 of 10 below %.1f, of %zu pictures), %.0f pictures a second; "
            "a look takes %.1f ms\n",
            what.c_str(), at(m_apart, .5), at(m_apart, .9), m_apart.size(), m_missed, at(m_stream, .5),
            at(m_stream, .9), m_stream.size(), during / (times.back() - times.front()), at(m_looks, .5));
    m_done();
  }
};
