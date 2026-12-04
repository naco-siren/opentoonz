#pragma once

#ifndef TLISTENERLIST_INCLUDED
#define TLISTENERLIST_INCLUDED

// The listeners of a core object that tells what changes in it (step 16 of
// doc/nexttoonz_core_noqt.md: what were Qt signals; the interface gets them
// back as Qt signals from its adapters). One rule for every such object:
//
//  - notify() calls the listeners at once, on the calling thread, in the
//    order they were added (as Qt's direct connections did);
//  - a listener may add or remove listeners, itself included, while it is
//    called: one added then is called from the next notification on, one
//    removed then is not called any more, not even later in the same
//    notification; the listener being called stays alive until it returns;
//  - the object that owns the list may be destroyed by a listener only if
//    nothing touches it afterwards: notify() reads nothing of the list once
//    the last listener returned, and checks whether the list is still alive
//    before each call.
//
// Not thread-safe: the owner is used on one thread (the interface's).

#include <functional>
#include <memory>
#include <utility>
#include <vector>

template <class... Args>
class TListenerList {
public:
  typedef std::function<void(Args...)> Listener;

  TListenerList() : m_alive(std::make_shared<bool>(true)) {}
  ~TListenerList() { *m_alive = false; }
  TListenerList(const TListenerList &)            = delete;
  TListenerList &operator=(const TListenerList &) = delete;

  //! Adds a listener; returns its id, for remove().
  int add(Listener listener) {
    const int id = m_nextId++;
    m_listeners.push_back(
        std::make_pair(id, std::make_shared<Listener>(std::move(listener))));
    return id;
  }

  //! Adds a listener before all the others (what was connected to a Qt
  //! signal before anything else: an owner's own reaction, which must run
  //! before the interface hears of the change).
  int addFront(Listener listener) {
    const int id = m_nextId++;
    m_listeners.insert(
        m_listeners.begin(),
        std::make_pair(id, std::make_shared<Listener>(std::move(listener))));
    return id;
  }

  //! Removes a listener (nothing if there is none of that id).
  void remove(int id) {
    for (auto it = m_listeners.begin(); it != m_listeners.end(); ++it)
      if (it->first == id) {
        m_listeners.erase(it);
        return;
      }
  }

  bool empty() const { return m_listeners.empty(); }

  void notify(Args... args) {
    if (m_listeners.empty()) return;
    // the listeners of now, kept alive while they are called
    const std::vector<std::pair<int, std::shared_ptr<Listener>>> now =
        m_listeners;
    const std::shared_ptr<bool> alive = m_alive;
    for (const auto &l : now) {
      if (!*alive) return;     // a listener destroyed the owner
      if (!contains(l.first)) continue;  // removed meanwhile
      (*l.second)(args...);
    }
  }

private:
  bool contains(int id) const {
    for (const auto &l : m_listeners)
      if (l.first == id) return true;
    return false;
  }

  std::vector<std::pair<int, std::shared_ptr<Listener>>> m_listeners;
  int m_nextId = 1;
  std::shared_ptr<bool> m_alive;
};

#endif
