#pragma once

#ifndef SHELLONIONSKIN_H
#define SHELLONIONSKIN_H

// The frames that shine through the current one, for a menu and for the marks
// on a timeline's ruler: which they are, and what the pointer does to them. No
// window system, so that every native shell can use it. None of it is in the
// history, as in the Qt application (OnionSkinSwitcher, RowArea).

#include "shell/shellapplication.h"

#include "toonz/onionskinmask.h"

#include <functional>
#include <memory>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZSHELL_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

struct DVAPI ShellOnionMark {
  int row = 0;  //!< Of the scene, now; there may be no such row.
  bool isFixed =
      false;  //!< It stays on that row; or goes with the current one.
  double opacity   = 0;     //!< How much of the drawing is seen.
  bool isAutomatic = true;  //!< The further away, the less.
};

class DVAPI ShellOnionSkin {
public:
  //! \p changed is told whoever changed them: another scene, for one.
  ShellOnionSkin(ShellApplication &app, std::function<void()> changed);
  ~ShellOnionSkin();
  ShellOnionSkin(const ShellOnionSkin &)            = delete;
  ShellOnionSkin &operator=(const ShellOnionSkin &) = delete;

  //! Some are seen. They are not while the scene plays, unless the
  //! preferences say so; that does not change what is told here.
  bool isOn() const;
  //! If there are no marks: with the three frames before.
  void setOn(bool isOn);

  //! Of all the columns, not of the current one alone.
  bool isWholeScene() const;
  void setWholeScene(bool isWhole);

  //! Also while it is off, for the ruler to show. In the order of the rows;
  //! where both kinds are on one row, the fixed one first.
  std::vector<ShellOnionMark> marks() const;
  bool hasMark(int row, bool isFixed) const;
  //! Between 0 and 1. False: there is no such mark.
  bool setOpacity(const ShellOnionMark &mark, double opacity);
  bool setAutomatic(const ShellOnionMark &mark);

  enum class Which { All, Fixed, Moving };
  void clear(Which which);

  // The pointer, on the ruler. What the press did to the first row, set or
  // took away, the others get that it is dragged over. Something else that
  // changes the marks or the current row ends it.

  //! False: the current row has no mark, or the preferences are against it.
  bool press(int row, bool isFixed);
  void drag(int row);
  void release();
  bool isDragging() const { return m_press != nullptr; }

private:
  ShellApplication &m_app;
  std::function<void()> m_changed;
  int m_maskListener, m_frameListener, m_sceneListener;
  bool m_isSetting = false;
  std::unique_ptr<OnionSkinMaskModifier> m_press;

  const OnionSkinMask &mask() const;
  void set(const OnionSkinMask &mask);
  bool setOpacityOf(const ShellOnionMark &mark, double opacity);
};

#endif
