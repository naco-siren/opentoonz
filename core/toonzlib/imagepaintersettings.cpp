// The settings of ImagePainter (toonz/imagepainter.h): data the core and the
// interface share. Out of imagepainter.cpp with step 17.1c of
// doc/nexttoonz_core_noqt.md, when the drawing went to toonzglview.

#include "toonz/imagepainter.h"
#include "toonz/flipbooksettings.h"

ImagePainter::VisualSettings::VisualSettings()
    : m_colorMask(0)
    , m_greytones(false)
    , m_doCompare(false)
    , m_defineLoadbox(false)
    , m_useLoadbox(false)
    , m_blankColor(TPixel::Transparent)
    , m_useTexture(false)
    , m_drawExternalBG(false)
    , m_showBBox(false)
    , m_sceneProperties(0)
    , m_recomputeIfNeeded(true)
    , m_drawBlankFrame(false)
    , m_useChecks(false)
    , m_gainStep(0) {
  if (FlipBookBlackBgToggle) m_bg = 0x40000;
  if (FlipBookWhiteBgToggle) m_bg = 0x80000;
  if (FlipBookCheckBgToggle) m_bg = 0x100000;
}

//-----------------------------------------------------------------------------

bool ImagePainter::VisualSettings::needRepaint(const VisualSettings &vs) const {
  return !(m_colorMask == vs.m_colorMask && m_greytones == vs.m_greytones &&
           m_bg == vs.m_bg && m_doCompare == vs.m_doCompare &&
           m_defineLoadbox == vs.m_defineLoadbox &&
           m_useLoadbox == vs.m_useLoadbox && m_useTexture == vs.m_useTexture &&
           m_drawExternalBG == vs.m_drawExternalBG &&
           m_gainStep == vs.m_gainStep);
}

//=============================================================================

ImagePainter::CompareSettings::CompareSettings()
    : m_compareX(0.5)
    , m_compareY(DefaultCompareValue)
    , m_dragCompareX(false)
    , m_dragCompareY(false)
    , m_swapCompared(false) {}
