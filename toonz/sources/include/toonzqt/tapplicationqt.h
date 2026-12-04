#pragma once

#ifndef TAPPLICATIONQT_H
#define TAPPLICATIONQT_H

// The application's handles as the interface sees them (step 16c of
// doc/nexttoonz_core_noqt.md): the same getters as TApplication, which
// gives the core's classes (TXsheetHandleCore...), returning the Qt classes
// (TXsheetHandle...) the application made, with their signals. Covariant
// returns: no cast anywhere. The tools' TTool::Application is this; the
// application (TApp) implements it.

#include "toonz/tapplication.h"
#include "toonz/palettecontroller.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/tframehandle.h"
#include "toonz/tfxhandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/tonionskinmaskhandle.h"
#include "toonz/tpalettehandle.h"
#include "toonz/tscenehandle.h"
#include "toonz/txsheethandle.h"
#include "toonz/txshlevelhandle.h"

class TApplicationQt : public TApplication {
public:
  TFrameHandle *getCurrentFrame() const override                 = 0;
  TXshLevelHandle *getCurrentLevel() const override              = 0;
  TXsheetHandle *getCurrentXsheet() const override               = 0;
  TObjectHandle *getCurrentObject() const override               = 0;
  TColumnHandle *getCurrentColumn() const override               = 0;
  TSceneHandle *getCurrentScene() const override                 = 0;
  TOnionSkinMaskHandle *getCurrentOnionSkin() const override     = 0;
  TPaletteHandle *getCurrentPalette() const override             = 0;
  TFxHandle *getCurrentFx() const override                       = 0;
  PaletteController *getPaletteController() const override       = 0;
};

#endif
