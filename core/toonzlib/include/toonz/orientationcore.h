#pragma once

#ifndef ORIENTATIONCORE_INCLUDED
#define ORIENTATIONCORE_INCLUDED

#include "tcommon.h"

#include <map>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// What the core takes from the xsheet's orientations (step 17f of
// doc/nexttoonz_core_noqt.md, decision Q17-E (a)): a few sizes in pixels,
// for the column fans TXsheet keeps per orientation and the waveform a sound
// level keeps per orientation. The layouts themselves (rectangles, lines,
// paths: orientation.h) are the interface's, in toonzqt.

enum class PredefinedDimension {
  LAYER,                 //! width of a layer column / height of layer row
  FRAME,                 //! height of frame row / width of frame column
  INDEX,                 //! index of this orientation in the array of all
  SOUND_AMPLITUDE,       //! amplitude of sound track, in pixels
  FRAME_LABEL_ALIGN,     //! alignment flag for frame number
  ONION_TURN,            //! onion handle turn in degrees
  QBOXLAYOUT_DIRECTION,  //! direction of QBoxLayout
  CENTER_ALIGN,          //! horizontal / vertical align
  CAMERA_LAYER,          //! width of a camera column / height of camera row
  SCALE_THRESHOLD,       //! scale threshold to simplify the view
  FRAME_AREA_EXPANSION   //! expansion of the frame area if it can have extra
                         //! space
};

//! An orientation as the core sees it: its sizes.
class DVAPI OrientationCore {
public:
  virtual ~OrientationCore() {}

  int dimension(PredefinedDimension which) const {
    return _dimensions.at(which);
  }

protected:
  void addDimension(PredefinedDimension which, int dimension) {
    _dimensions[which] = dimension;
  }

private:
  std::map<PredefinedDimension, int> _dimensions;
};

//! The orientations the core uses: the interface's (Orientations of
//! orientation.h), once the program has said where they come from with
//! setProvider(); otherwise built-in ones with the sizes of the default
//! layout (orientationcore.cpp; a test of the build with Qt checks them
//! against the interface's).
class DVAPI OrientationsCore {
public:
  static const int COUNT = 2;

  static const OrientationCore *topToBottom();
  static const OrientationCore *leftToRight();
  static const std::vector<const OrientationCore *> &all();

  //! The built-in ones, whatever the provider (for that test).
  static const std::vector<const OrientationCore *> &builtIn();

  //! Gives the interface's orientations, top to bottom first. Called the
  //! first time the core asks, as the interface's were made then before
  //! (they read the layout from the preferences).
  typedef std::vector<const OrientationCore *> (*Provider)();
  //! Set once, at start-up, before any xsheet is made.
  static void setProvider(Provider provider);
};

#endif
