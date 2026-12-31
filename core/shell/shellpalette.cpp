#include "shell/shellpalette.h"

#include "toonz/palettecmd.h"
#include "toonz/tpalettehandlecore.h"

#include <algorithm>

namespace {

// PageViewer::drawColorChip()
bool isPlain(const TColorStyle &style) {
  const int tag = style.getTagId();
  return tag == 3 || tag == 2001 || tag == 2002;
}

// Some have several colours, of which one is the current one: as
// StyleEditor::onColorChanged()
bool isParam(const TColorStyle &style, int param) {
  return param >= 0 && param < style.getColorParamCount();
}
TPixel32 colorOf(const TColorStyle &style, int param) {
  return isParam(style, param) ? style.getColorParamValue(param)
                               : style.getMainColor();
}
void setColorOf(TColorStyle &style, int param, const TPixel32 &color) {
  if (isParam(style, param))
    style.setColorParamValue(param, color);
  else
    style.setMainColor(color);
  style.invalidateIcon();
}

}  // namespace

//-----------------------------------------------------------------------------

ShellPalette::ShellPalette(ShellApplication &app,
                           std::function<void(Change)> changed)
    : m_app(app), m_changed(std::move(changed)) {
  m_paletteListener =
      handle()->addListener([this](TPaletteHandleCore::Event e, bool) {
        switch (e) {
        case TPaletteHandleCore::Event::PaletteSwitched:
          letGo();
          followFrame();
          showCurrentPage();
          update();
          break;
        case TPaletteHandleCore::Event::PaletteChanged: {
          // The style that was drawn with is gone, as after the undo of a new
          // one. (TPaletteHandleCore::setPalette() has the same way out)
          TPalette *p = palette();
          if (p && current() >= 0 && !p->getStylePage(current()) &&
              p->getStylePage(1))
            handle()->setStyleIndex(1);
          update();
          break;
        }
        case TPaletteHandleCore::Event::ColorStyleSwitched:
          letGo();
          showCurrentPage();
          update();
          break;
        case TPaletteHandleCore::Event::ColorStyleChanged:
        case TPaletteHandleCore::Event::PaletteLockChanged:
          update();
          break;
        default:
          break;
        }
      });
  // PaletteViewer::onFrameSwitched()
  m_frameListener =
      m_app.getCurrentFrame()->addListener([this](TFrameHandleCore::Event e) {
        if (e != TFrameHandleCore::Event::FrameSwitched) return;
        letGo();
        followFrame();
        update();
      });
  followFrame();
  showCurrentPage();
  update();
}

ShellPalette::~ShellPalette() {
  letGo();
  m_app.getCurrentFrame()->removeListener(m_frameListener);
  handle()->removeListener(m_paletteListener);
}

//-----------------------------------------------------------------------------

TPaletteHandleCore *ShellPalette::handle() const {
  return m_app.getPaletteController()->getCurrentLevelPalette();
}

TPalette *ShellPalette::palette() const { return handle()->getPalette(); }

int ShellPalette::current() const {
  return palette() ? handle()->getStyleIndex() : -1;
}

bool ShellPalette::isLocked() const {
  return palette() && palette()->isLocked();
}

bool ShellPalette::mayChange() const {
  return palette() && !isLocked() && !m_app.getCurrentTool()->isToolBusy();
}

TRaster32P ShellPalette::icon(int style, const TDimension &size) const {
  TColorStyle *s = palette() ? palette()->getStyle(style) : nullptr;
  return s && size.lx > 0 && size.ly > 0 ? s->getIcon(size) : TRaster32P();
}

//-----------------------------------------------------------------------------

// An animated palette is shown, and changed, as it is at the current frame
void ShellPalette::followFrame() {
  if (TPalette *p = palette())
    p->setFrame(m_app.getCurrentFrame()->getFrameIndex());
}

void ShellPalette::showCurrentPage() {
  if (!palette()) return;
  if (TPalette::Page *page = palette()->getStylePage(current()))
    m_page = page->getIndex();
}

// (It is said again and again of the same one, when the layer is another)
void ShellPalette::update() {
  std::vector<std::wstring> pages;
  std::vector<ShellPaletteStyle> styles;
  TPalette *p = palette();
  if (p) {
    for (int i = 0; i < p->getPageCount(); ++i)
      pages.push_back(p->getPage(i)->getName());
    m_page = std::max(0, std::min(m_page, (int)pages.size() - 1));
    if (TPalette::Page *page = p->getPage(m_page))
      for (int i = 0; i < page->getStyleCount(); ++i) {
        const TColorStyle *style = page->getStyle(i);
        if (!style) continue;
        styles.emplace_back();
        ShellPaletteStyle &s = styles.back();
        s.id                 = page->getStyleId(i);
        s.name               = style->getName();
        s.color              = style->getMainColor();
        s.isPlain            = ::isPlain(*style);
        s.isAutopaint        = style->getFlags() != 0;
      }
  } else
    m_page = 0;

  if (hasColor()) {
    const TPixel32 now =
        colorOf(*p->getStyle(current()), handle()->getStyleParamIndex());
    // (what is grey or black was perhaps chosen with a hue)
    if (now != m_color) m_wheelColor = ColorWheel::fromPixel(now);
    m_color = now;
  } else
    m_color = TPixel32::Transparent, m_wheelColor = ColorWheel::Color();

  bool isSame = p == m_shown.getPointer() && pages == m_pages &&
                styles.size() == m_styles.size();
  for (size_t i = 0; isSame && i < styles.size(); ++i)
    isSame = styles[i].id == m_styles[i].id;
  m_shown = p;
  m_pages.swap(pages);
  m_styles.swap(styles);
  if (m_changed) m_changed(isSame ? Change::Values : Change::Styles);
}

//-----------------------------------------------------------------------------

bool ShellPalette::showPage(int page) {
  if (page < 0 || page >= (int)m_pages.size()) return false;
  if (page != m_page) m_page = page, update();
  return true;
}

bool ShellPalette::select(int style) {
  if (!palette() || !palette()->getStylePage(style) ||
      m_app.getCurrentTool()->isToolBusy())
    return false;
  if (style != current()) handle()->setStyleIndex(style);
  return true;
}

bool ShellPalette::addStyle() {
  if (!mayChange()) return false;
  TPalette::Page *page = palette()->getPage(m_page);
  if (!page) return false;
  PaletteCmd::createStyle(handle(), page);
  return true;
}

bool ShellPalette::addPage() {
  if (!mayChange()) return false;
  PaletteCmd::addPage(handle());
  return showPage((int)m_pages.size() - 1);
}

bool ShellPalette::renameStyle(int style, const std::wstring &name) {
  if (!mayChange() || name.empty() || !select(style)) return false;
  PaletteCmd::renamePaletteStyle(handle(), name);
  return true;
}

bool ShellPalette::renamePage(int page, const std::wstring &name) {
  if (!mayChange() || name.empty() || page < 0 || page >= (int)m_pages.size())
    return false;
  if (name != m_pages[page])
    PaletteCmd::renamePalettePage(handle(), page, name);
  return true;
}

//=============================================================================
// The colour
//-----------------------------------------------------------------------------

// StyleEditor::onStyleSwitched(), setStyle(); there a texture whose colour is
// changed becomes a plain colour
bool ShellPalette::hasColor() const {
  if (!palette() || current() <= 0) return false;
  const TColorStyle *style = palette()->getStyle(current());
  if (!style || !style->hasMainColor()) return false;
  const std::wstring from = style->getGlobalName();
  return from.empty() || from[0] == L'-';  // or it is the studio palette's
}

int ShellPalette::most(Channel channel) {
  return channel == Hue ? 359 : channel >= Saturation ? 100 : 255;
}

int ShellPalette::channel(Channel channel) const {
  switch (channel) {
  case Red:
    return m_color.r;
  case Green:
    return m_color.g;
  case Blue:
    return m_color.b;
  case Matte:
    return m_color.m;
  case Hue:
    return m_wheelColor.hue;
  case Saturation:
    return m_wheelColor.saturation;
  default:
    return m_wheelColor.value;
  }
}

//-----------------------------------------------------------------------------

bool ShellPalette::setChannel(Channel channel, int value, bool isDragging) {
  value = std::min(std::max(value, 0), most(channel));
  if (channel <= Matte) {
    TPixel32 color                = m_color;
    (channel == Red     ? color.r
     : channel == Green ? color.g
     : channel == Blue  ? color.b
                        : color.m) = value;
    return setColor(color, isDragging);
  }
  ColorWheel::Color color                 = m_wheelColor;
  (channel == Hue          ? color.hue
   : channel == Saturation ? color.saturation
                           : color.value) = value;
  return setWheelColor(color, isDragging);
}

bool ShellPalette::setWheelColor(const ColorWheel::Color &color,
                                 bool isDragging) {
  // (the wheel is coarser than the colours are: what it counts as the same
  // stays as it is)
  const TPixel32 to = ColorWheel::toPixel(color, m_color.m);
  return apply(
      to == ColorWheel::toPixel(m_wheelColor, m_color.m) ? m_color : to, color,
      isDragging);
}

bool ShellPalette::setColor(const TPixel32 &color, bool isDragging) {
  // (only the matte: as grey as it was)
  const bool isLike =
      color.r == m_color.r && color.g == m_color.g && color.b == m_color.b;
  return apply(color, isLike ? m_wheelColor : ColorWheel::fromPixel(color),
               isDragging);
}

// StyleEditor::onColorChanged(), copyEditedStyleToPalette()
bool ShellPalette::apply(const TPixel32 &color, const ColorWheel::Color &wheel,
                         bool isDragging) {
  if (!hasColor() || !mayChange()) return false;
  TPalette *p     = palette();
  const int id    = current();
  const bool isOn = m_before.getPointer() != nullptr;
  m_wheelColor    = wheel;
  if (color == m_color && !isOn) {
    // of a grey only the hue, or nothing
    if (m_changed) m_changed(Change::Values);
    return true;
  }
  if (!isOn) {
    m_draggedPalette = p;
    m_draggedStyle   = id;
    m_before         = p->getStyle(id)->clone();
  }

  const TColorStyleP before = m_before;
  TColorStyleP now          = p->getStyle(id)->clone();
  setColorOf(*now, handle()->getStyleParamIndex(), color);
  const bool isChanged = !(*before == *now);
  // of the studio palette's, and no longer like it
  if (isChanged && !now->getGlobalName().empty() &&
      !now->getOriginalName().empty())
    now->setIsEditedFlag(true);
  p->setStyle(id, now->clone());
  m_color = color;
  if (!isDragging) {
    m_before         = TColorStyleP();
    m_draggedPalette = TPaletteP();
    if (isChanged) PaletteCmd::addStyleChangedUndo(handle(), id, *before, *now);
    if (p->isKeyframe(id, p->getFrame())) p->setKeyframe(id, p->getFrame());
    p->setDirtyFlag(true);
  }
  handle()->notifyColorStyleChanged(isDragging);
  return true;
}

// Something else came before the end of a drag, for which there is no undo
// then: as if it had not been
void ShellPalette::letGo() {
  if (!m_before) return;
  m_draggedPalette->setStyle(m_draggedStyle, m_before->clone());
  m_before         = TColorStyleP();
  m_draggedPalette = TPaletteP();
}
