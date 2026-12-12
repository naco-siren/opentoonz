// ToonzGlView::install() (toonz/toonzglview.h, step 17.1d of
// doc/nexttoonz_core_noqt.md).

#include "toonz/toonzglview.h"

#include <mutex>

void ToonzGlView::install() {
  static std::once_flag once;
  std::call_once(once, [] {
    installStageGl();
    installSceneRenders();
    installTextures();
    installPlasticDeformerFx();
    installVectorRasterizer();  // 17.1e
    installStyles();            // 17.1e
  });
}
