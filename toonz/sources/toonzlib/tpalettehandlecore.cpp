

#include "toonz/tpalettehandlecore.h"

#include <algorithm>

#include <QObject>
#include <QString>

#include "tundo.h"
#include "historytypes.h"

//=============================================================================
// AutopaintToggleUndo
//-----------------------------------------------------------------------------

namespace {
class AutopaintToggleUndo final : public TUndo {
  TPaletteHandleCore *m_paletteHandle;
  TPaletteP m_palette;
  int m_styleId;
  bool m_flag;

public:
  AutopaintToggleUndo(TPaletteHandleCore *paletteHandle, int styleId)
      : m_paletteHandle(paletteHandle)
      , m_palette(paletteHandle->getPalette())
      , m_styleId(styleId) {}

  void toggleAutopaint() const {
    TColorStyle *s = m_palette->getStyle(m_styleId);
    s->setFlags(s->getFlags() == 0 ? 1 : 0);
    m_paletteHandle->notifyColorStyleChanged();
  }

  void undo() const override { toggleAutopaint(); }

  void redo() const override { toggleAutopaint(); }

  void onAdd() override { redo(); }

  int getSize() const override { return sizeof(*this); }

  std::wstring getHistoryString() override {
    return (QObject::tr("Toggle Autopaint Option  Palette : %1  Style#%2")
        .arg(QString::fromStdWString(m_palette->getPaletteName()))
        .arg(QString::number(m_styleId))).toStdWString();
  }

  int getHistoryType() override { return HistoryType::Palette; }
};

}  // namespace

//=============================================================================
// TPaletteHandleCore
//-----------------------------------------------------------------------------

TPaletteHandleCore::TPaletteHandleCore()
    : m_palette(nullptr), m_styleIndex(-1), m_styleParamIndex(-1) {
  connectBroadcasts(this);
}

//-----------------------------------------------------------------------------

TPaletteHandleCore::~TPaletteHandleCore() {
  // as Qt's connections go with the objects at either end
  for (TPaletteHandleCore *r : m_receivers)
    if (r != this)
      r->m_sources.erase(std::remove(r->m_sources.begin(), r->m_sources.end(), this),
                         r->m_sources.end());
  for (TPaletteHandleCore *s : m_sources)
    if (s != this)
      s->m_receivers.erase(
          std::remove(s->m_receivers.begin(), s->m_receivers.end(), this),
          s->m_receivers.end());
}

//-----------------------------------------------------------------------------

TPalette *TPaletteHandleCore::getPalette() const { return m_palette; }

//-----------------------------------------------------------------------------

int TPaletteHandleCore::getStyleIndex() const { return m_styleIndex; }

//-----------------------------------------------------------------------------

int TPaletteHandleCore::getStyleParamIndex() const { return m_styleParamIndex; }

//-----------------------------------------------------------------------------

TColorStyle *TPaletteHandleCore::getStyle() const {
  if (!m_palette || m_styleIndex == -1) return 0;
  return m_palette->getStyle(m_styleIndex);
}

//-----------------------------------------------------------------------------

bool TPaletteHandleCore::connectBroadcasts(TPaletteHandleCore *receiver) {
  m_receivers.push_back(receiver);
  receiver->m_sources.push_back(this);
  return true;
}

//-----------------------------------------------------------------------------

bool TPaletteHandleCore::disconnectBroadcasts(TPaletteHandleCore *receiver) {
  const auto before = m_receivers.size();
  m_receivers.erase(
      std::remove(m_receivers.begin(), m_receivers.end(), receiver),
      m_receivers.end());
  if (m_receivers.size() == before) return false;
  receiver->m_sources.erase(
      std::remove(receiver->m_sources.begin(), receiver->m_sources.end(), this),
      receiver->m_sources.end());
  return true;
}

//-----------------------------------------------------------------------------

// The receivers connected now, each told while it is still connected (a
// receiver connected meanwhile is told from the next time on), as Qt's
// signal-to-signal connections did.
bool TPaletteHandleCore::broadcast(Event broadcastEvent, Event event,
                                   bool value) {
  const auto alive = m_listeners.alive();
  if (!notify(broadcastEvent, value)) return false;
  const std::vector<TPaletteHandleCore *> receivers = m_receivers;
  for (TPaletteHandleCore *r : receivers) {
    if (!*alive) return false;
    // (a receiver destroyed meanwhile has left the list)
    if (std::find(m_receivers.begin(), m_receivers.end(), r) !=
        m_receivers.end())
      r->notify(event, value);
  }
  return *alive;
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::setPalette(TPalette *palette, int styleIndex) {
  if (palette) {
    if (styleIndex < 0) {
      styleIndex = palette->getCurrentStyleId();
      if (!palette->getStylePage(styleIndex)) {  // in case the style is deleted
        styleIndex = 1;
        palette->setCurrentStyleId(styleIndex);
      }
    } else
      palette->setCurrentStyleId(styleIndex);
  }

  if (m_palette == palette)
    setStyleIndex(styleIndex);
  else {
    m_palette         = palette;
    m_styleIndex      = styleIndex;
    m_styleParamIndex = 0;

    if (!notify(Event::PaletteSwitched)) return;
    // to let ColorFieldEditorController to update the controller
    broadcast(Event::BroadcastColorStyleSwitched, Event::ColorStyleSwitched);
  }
}

//-----------------------------------------------------------------------------
// forceEmit flag is used in PageViewer and StylePicker tool.
// See the comment in PageViewer::setCurrentStyleIndex() and
// StylePickerTool::pick()

void TPaletteHandleCore::setStyleIndex(int index, bool forceEmit) {
  if (m_styleIndex != index || m_styleParamIndex != 0 || forceEmit) {
    if (m_palette) m_palette->setCurrentStyleId(index);
    m_styleIndex      = index;
    m_styleParamIndex = 0;
    broadcast(Event::BroadcastColorStyleSwitched, Event::ColorStyleSwitched);
  }
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::setStyleParamIndex(int index) {
  if (m_styleParamIndex != index) {
    m_styleParamIndex = index;
    broadcast(Event::BroadcastColorStyleSwitched, Event::ColorStyleSwitched);
  }
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::notifyPaletteChanged() {
  broadcast(Event::BroadcastPaletteChanged, Event::PaletteChanged);
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::notifyPaletteTitleChanged() {
  broadcast(Event::BroadcastPaletteTitleChanged, Event::PaletteTitleChanged);
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::notifyColorStyleSwitched() {
  broadcast(Event::BroadcastColorStyleSwitched, Event::ColorStyleSwitched);
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::notifyColorStyleChanged(bool onDragging,
                                                 bool setDirtyFlag) {
  if (setDirtyFlag && getPalette() && !getPalette()->getDirtyFlag())
    getPalette()->setDirtyFlag(true);

  if (!broadcast(Event::BroadcastColorStyleChanged, Event::ColorStyleChanged,
                 onDragging))
    return;

  if (!onDragging)
    broadcast(Event::BroadcastColorStyleChangedOnMouseRelease,
              Event::ColorStyleChangedOnMouseRelease);
}

//-----------------------------------------------------------------------------

void TPaletteHandleCore::toggleAutopaint() {
  int index = getStyleIndex();
  if (index > 0) {
    TUndoManager::manager()->add(new AutopaintToggleUndo(this, index));
  }
}
