#pragma once

#ifndef TOOLLISTENERS_H
#define TOOLLISTENERS_H

#include <functional>
#include <utility>
#include <vector>

//! The listeners a tool has put on the application's handles (and on
//! anything else with addListener() and removeListener()), to take them off
//! together: what connect() and disconnect() did for the tools. clear() needs
//! what they were put on to be there still. The destructor takes nothing off:
//! the tools are static objects, destroyed when the handles are gone.
class ToolListeners {
public:
  ToolListeners() {}
  ToolListeners(const ToolListeners &)            = delete;
  ToolListeners &operator=(const ToolListeners &) = delete;

  template <class Handle, class Listener>
  void add(Handle *handle, Listener listener) {
    if (!handle) return;
    const int id = handle->addListener(std::move(listener));
    m_removers.push_back([handle, id]() { handle->removeListener(id); });
  }

  void clear() {
    for (const std::function<void()> &remove : m_removers) remove();
    m_removers.clear();
  }

  bool empty() const { return m_removers.empty(); }

private:
  std::vector<std::function<void()>> m_removers;
};

//! The same, taken off when this is destroyed: for the widgets, which go
//! before what they listen to.
class ToolListenersScope final : public ToolListeners {
public:
  ~ToolListenersScope() { clear(); }
};

#endif
