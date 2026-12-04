#pragma once

#ifndef TOONZQT_QTSTD_INCLUDED
#define TOONZQT_QTSTD_INCLUDED

// Qt's containers as the standard ones the core takes (step 17b of
// doc/nexttoonz_core_noqt.md): the interface keeps its QList where it
// builds the arguments and converts them where it calls the core.

#include <QList>
#include <QPair>

#include <utility>
#include <vector>

template <typename T>
std::vector<T> toStd(const QList<T> &list) {
  return std::vector<T>(list.begin(), list.end());
}

template <typename A, typename B>
std::vector<std::pair<A, B>> toStd(const QList<QPair<A, B>> &list) {
  std::vector<std::pair<A, B>> v;
  v.reserve(list.size());
  for (const QPair<A, B> &p : list) v.emplace_back(p.first, p.second);
  return v;
}

#endif
