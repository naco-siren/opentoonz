#pragma once

#ifndef TPARALLEL_H
#define TPARALLEL_H

// Short pieces of work done by several threads at once, for loops over
// pixels: the caller waits and works along. For jobs that go on in the
// background there is TThread::Executor (tthread.h).

#include "tcommon.h"

#include <functional>

#undef DVAPI
#undef DVVAR
#ifdef TNZCORE_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

namespace TParallel {

//! How many work on a call, the caller included: as many as there are
//! processors, but no more than eight, unless the environment says
//! otherwise (NEXTTOONZ_THREADS) or setThreadCount() did.
DVAPI int threadCount();
//! 1: the caller alone. 0: as if never called.
DVAPI void setThreadCount(int count);

//! Calls \p work with each number from 0 to \p count - 1, from several
//! threads and in no order, and returns when all are done.
/*!
  They share one set of threads, whoever calls: when those are busy, the
  caller does all of it. Called from inside \p work it does as well. What
  \p work throws comes out here, the first of them.
*/
DVAPI void forEach(int count, const std::function<void(int)> &work);

//! Calls \p work with bands [from, to) of the rows [\p from, \p to), each of
//! \p rowLength pixels; with all of them at once if there are few.
DVAPI void forRows(int from, int to, int rowLength,
                   const std::function<void(int, int)> &work);

//! From now on the calling thread does all of these by itself: for one of
//! several that work on something in the background, each on its own part.
DVAPI void workAlone();

}  // namespace TParallel

#endif  // TPARALLEL_H
