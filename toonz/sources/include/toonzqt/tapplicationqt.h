#pragma once

#ifndef TAPPLICATIONQT_H
#define TAPPLICATIONQT_H

// The application's handles as the interface sees them (step 16c of
// doc/nexttoonz_core_noqt.md): the same getters as TApplication, which
// gives the core's classes (TXsheetHandleCore...), returning the Qt classes
// (TXsheetHandle...) the application made, with their signals. Covariant
// returns: no cast anywhere. The application (TApp) implements it. The tools'
// TTool::Application is TApplication, without Qt; what of theirs is made of
// Qt (the option bars) asks toolApplicationQt()
// (tools/toolapplicationqt.h).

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
#include "tools/toolhandle.h"
#include "toonzqt/tselectionhandle.h"

class TApplicationQt : public TApplication {
public:
  TFrameHandle *getCurrentFrame() const override                 = 0;
  TXshLevelHandle *getCurrentLevel() const override              = 0;
  TXsheetHandle *getCurrentXsheet() const override               = 0;
  TObjectHandle *getCurrentObject() const override               = 0;
  TColumnHandle *getCurrentColumn() const override               = 0;
  TSceneHandle *getCurrentScene() const override                 = 0;
  TOnionSkinMaskHandle *getCurrentOnionSkin() const override     = 0;
  ToolHandle *getCurrentTool() const override                    = 0;
  TPaletteHandle *getCurrentPalette() const override             = 0;
  TSelectionHandle *getCurrentSelection() const override         = 0;
  TFxHandle *getCurrentFx() const override                       = 0;
  PaletteController *getPaletteController() const override       = 0;
};

#endif
