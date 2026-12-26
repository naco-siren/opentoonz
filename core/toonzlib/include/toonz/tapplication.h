#pragma once

#ifndef TAPPLICATION_H
#define TAPPLICATION_H

//====================================================

//    Forward declarations

class TFrameHandleCore;
class TXshLevelHandleCore;
class TXsheetHandleCore;
class TObjectHandleCore;
class TColumnHandleCore;
class TSceneHandleCore;
class ToolHandleCore;
class TSelectionHandleCore;
class TOnionSkinMaskHandleCore;
class TPaletteHandleCore;
class TFxHandleCore;
class PaletteControllerCore;
class TColorStyle;

//====================================================

/*!
  TApplication defines the base interface for a handle class
  (typically implemented as a singleton) to global Toonz handles.
*/

class TApplication {
public:
  TApplication() {}
  virtual ~TApplication() {}

  virtual TFrameHandleCore *getCurrentFrame() const             = 0;
  virtual TXshLevelHandleCore *getCurrentLevel() const          = 0;
  virtual TXsheetHandleCore *getCurrentXsheet() const           = 0;
  virtual TObjectHandleCore *getCurrentObject() const           = 0;
  virtual TColumnHandleCore *getCurrentColumn() const           = 0;
  virtual TSceneHandleCore *getCurrentScene() const             = 0;
  virtual ToolHandleCore *getCurrentTool() const                = 0;
  virtual TSelectionHandleCore *getCurrentSelection() const     = 0;
  virtual TOnionSkinMaskHandleCore *getCurrentOnionSkin() const = 0;
  virtual TPaletteHandleCore *getCurrentPalette() const         = 0;
  virtual TFxHandleCore *getCurrentFx() const                   = 0;
  virtual PaletteControllerCore *getPaletteController() const   = 0;

  // Current Palette (PaletteControllerCore) methods
  virtual TColorStyle *getCurrentLevelStyle() const = 0;
  virtual int getCurrentLevelStyleIndex() const     = 0;
  virtual void setCurrentLevelStyleIndex(int index,
                                         bool forceUpdate = false) = 0;
};

#endif  // TAPPLICATION_H
