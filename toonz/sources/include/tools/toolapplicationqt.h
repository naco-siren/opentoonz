#pragma once

#ifndef TOOLAPPLICATIONQT_H
#define TOOLAPPLICATIONQT_H

#include "tools/tool.h"
#include "toonzqt/tapplicationqt.h"

#include <cassert>

//! The tools' application as the interface knows it, with the handles that
//! have Qt signals: for what of the tools is made of Qt (the option bars).
//! The Qt program's is always one of these.
inline TApplicationQt *toolApplicationQt() {
  TApplication *app = TTool::getApplication();
  assert(!app || dynamic_cast<TApplicationQt *>(app));
  return static_cast<TApplicationQt *>(app);
}

#endif
