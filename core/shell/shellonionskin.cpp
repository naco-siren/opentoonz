#include "shell/shellonionskin.h"

#include "toonz/preferences.h"

#include <algorithm>

ShellOnionSkin::ShellOnionSkin(ShellApplication &app,
                               std::function<void()> changed)
    : m_app(app), m_changed(std::move(changed)) {
  m_maskListener = m_app.getCurrentOnionSkin()->addListener(
      [this](TOnionSkinMaskHandleCore::Event e) {
        if (!m_isSetting) m_press.reset();
        if (e == TOnionSkinMaskHandleCore::Event::OnionSkinMaskChanged &&
            m_changed)
          m_changed();
      });
  m_frameListener =
      m_app.getCurrentFrame()->addListener([this](TFrameHandleCore::Event e) {
        if (e == TFrameHandleCore::Event::FrameSwitched) m_press.reset();
      });
  // (the application clears the marks then, and says nothing)
  m_sceneListener = m_app.getCurrentScene()->addListener(
      [this](const TSceneHandleCore::Notification &n) {
        if (n.event != TSceneHandleCore::Event::SceneSwitched) return;
        m_press.reset();
        if (m_changed) m_changed();
      });
}

ShellOnionSkin::~ShellOnionSkin() {
  m_app.getCurrentScene()->removeListener(m_sceneListener);
  m_app.getCurrentFrame()->removeListener(m_frameListener);
  m_app.getCurrentOnionSkin()->removeListener(m_maskListener);
}

//-----------------------------------------------------------------------------

const OnionSkinMask &ShellOnionSkin::mask() const {
  return m_app.getCurrentOnionSkin()->getOnionSkinMask();
}

void ShellOnionSkin::set(const OnionSkinMask &mask) {
  TOnionSkinMaskHandleCore *handle = m_app.getCurrentOnionSkin();
  m_isSetting                      = true;
  handle->setOnionSkinMask(mask);
  handle->notifyOnionSkinMaskChanged();
  m_isSetting = false;
}

//-----------------------------------------------------------------------------

bool ShellOnionSkin::isOn() const {
  return mask().isEnabled() && !mask().isEmpty();
}

// OnionSkinSwitcher::activate() and deactivate()
void ShellOnionSkin::setOn(bool on) {
  if (on == isOn()) return;
  release();
  OnionSkinMask mask = this->mask();
  if (on && mask.isEmpty())
    for (int row : {-1, -2, -3}) mask.setMos(row, true);
  mask.enable(on);
  set(mask);
}

bool ShellOnionSkin::isWholeScene() const { return mask().isWholeScene(); }

void ShellOnionSkin::setWholeScene(bool isWhole) {
  release();
  OnionSkinMask mask = this->mask();
  mask.setIsWholeScene(isWhole);
  set(mask);
}

//-----------------------------------------------------------------------------

std::vector<ShellOnionMark> ShellOnionSkin::marks() const {
  const OnionSkinMask &mask = this->mask();
  const int current         = m_app.getCurrentFrame()->getFrame();

  // The automatic ones go by how many marks they are away, not frames, as
  // Stage has them
  std::vector<int> rows;
  mask.getAll(current, rows);
  const auto distance = [&](int row) {
    const auto at     = std::lower_bound(rows.begin(), rows.end(), row);
    const auto middle = std::lower_bound(rows.begin(), rows.end(), current);
    return row < current ? int(at - middle) : int(at - middle) + 1;
  };
  const auto make = [&](int row, bool isFixed, double opacity) {
    ShellOnionMark mark;
    mark.row         = row;
    mark.isFixed     = isFixed;
    mark.isAutomatic = opacity < 0;
    mark.opacity     = mark.isAutomatic
                           ? 1 - OnionSkinMask::getOnionSkinFade(distance(row))
                           : opacity;
    return mark;
  };

  std::vector<ShellOnionMark> marks;
  for (int i = 0; i < mask.getFosCount(); ++i) {
    const int row = mask.getFos(i);
    marks.push_back(make(row, true, mask.getFosOpacity(row)));
  }
  for (int i = 0; i < mask.getMosCount(); ++i) {
    const int by = mask.getMos(i);
    marks.push_back(make(current + by, false, mask.getMosOpacity(by)));
  }
  std::stable_sort(marks.begin(), marks.end(),
                   [](const ShellOnionMark &a, const ShellOnionMark &b) {
                     return a.row < b.row;
                   });
  return marks;
}

bool ShellOnionSkin::hasMark(int row, bool isFixed) const {
  return isFixed ? mask().isFos(row)
                 : mask().isMos(row - m_app.getCurrentFrame()->getFrame());
}

// OnionSkinOpacityPopup::commitOpacity()
bool ShellOnionSkin::setOpacityOf(const ShellOnionMark &mark, double opacity) {
  release();
  OnionSkinMask mask = this->mask();
  const int by       = mark.row - m_app.getCurrentFrame()->getFrame();
  if (!hasMark(mark.row, mark.isFixed)) return false;
  if (mark.isFixed)
    mask.setFosOpacity(mark.row, opacity);
  else
    mask.setMosOpacity(by, opacity);
  set(mask);
  return true;
}

bool ShellOnionSkin::setOpacity(const ShellOnionMark &mark, double opacity) {
  return setOpacityOf(mark, std::min(1.0, std::max(0.0, opacity)));
}

bool ShellOnionSkin::setAutomatic(const ShellOnionMark &mark) {
  return setOpacityOf(mark, -1);
}

void ShellOnionSkin::clear(Which which) {
  release();
  OnionSkinMask mask = this->mask();
  if (which != Which::Moving)
    while (mask.getFosCount() > 0) mask.setFos(mask.getFos(0), false);
  if (which != Which::Fixed)
    while (mask.getMosCount() > 0) mask.setMos(mask.getMos(0), false);
  set(mask);
}

//-----------------------------------------------------------------------------
// The pointer: OnionSkinMaskModifierTool of the Qt application

bool ShellOnionSkin::press(int row, bool isFixed) {
  release();
  const int current = m_app.getCurrentFrame()->getFrame();
  if (row < 0 || row == current ||
      !Preferences::instance()->isOnionSkinEnabled())
    return false;
  m_press.reset(new OnionSkinMaskModifier(mask(), current));
  m_press->click(row, isFixed);
  set(m_press->getMask());
  return true;
}

void ShellOnionSkin::drag(int row) {
  if (!m_press) return;
  m_press->drag(std::max(0, row));
  set(m_press->getMask());
}

void ShellOnionSkin::release() { m_press.reset(); }
