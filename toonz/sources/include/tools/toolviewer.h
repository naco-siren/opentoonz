#pragma once

#ifndef TOOLVIEWER_H
#define TOOLVIEWER_H

// The viewer of the Qt application that tools draw in: a widget with OpenGL.
// The tools themselves know the TToolViewport of it.

#include "tools/toolviewport.h"

#include "toonzqt/glwidget_for_highdpi.h"
#include "toonzqt/imageutils.h"

class TToolViewer : public GLWidgetForHighDpi, public TToolViewport {
public:
  TToolViewer(ImageUtils::FullScreenWidget *parent = nullptr)
      : GLWidgetForHighDpi(parent) {}

  double getDevPixRatio() const override {
    return GLWidgetForHighDpi::getDevPixRatio();
  }

  void setFocus() override = 0;
};

#endif
