#pragma once

#ifndef SHELLTOOLOPTIONS_H
#define SHELLTOOLOPTIONS_H

// The options of the current tool as a table, for a shell to make its controls
// from (section 9.2 of doc/nexttoonz_native_shell_tools.md): what they are
// called, what they can be and what they are. All of them, whatever the others
// are; the Qt application hides or disables some.

#include "shell/shellapplication.h"

#include <functional>
#include <string>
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

class TProperty;

struct DVAPI ShellToolOption {
  enum Kind {
    Number,  //!< \p value; with isPair up to \p second, which is not less
    Toggle,  //!< \p value: 0 or 1
    Choice,  //!< \p value: which of \p choices, -1: there are none
    Text     //!< \p text
  };

  // What the control is made from
  std::string id;      //!< What it is asked for by.
  std::wstring label;  //!< May be empty.
  Kind kind     = Text;
  bool isPair   = false;
  bool isWhole  = false;  //!< Whole numbers only.
  bool isLinear = true;
  //! (Some sizes may be typed in greater in the Qt application. The tools work
  //! at a short line of ten thousand for minutes, and with a much greater size
  //! the memory is not enough.)
  double least = 0, most = 0;
  std::vector<std::wstring> choices;

  // What it shows
  double value = 0, second = 0;
  std::wstring text;

  bool isLikeControl(const ShellToolOption &other) const;
  bool isLikeValue(const ShellToolOption &other) const;

  //! Where on a slider, 0 to 1, a number is, and back: the ones that are not
  //! linear have half of the slider for the first fiftieth, as in the Qt
  //! application.
  double placeOf(double number) const;
  double numberAt(double place) const;
};

class DVAPI ShellToolOptions {
public:
  enum class Change {
    Options,  //!< They are others: the controls have to be made again.
    Values
  };

  //! \p changed is told whoever changed them, the tool too.
  ShellToolOptions(ShellApplication &app, std::function<void(Change)> changed);
  ~ShellToolOptions();
  ShellToolOptions(const ShellToolOptions &)            = delete;
  ShellToolOptions &operator=(const ShellToolOptions &) = delete;

  const std::vector<ShellToolOption> &options() const { return m_options; }
  const ShellToolOption *find(const std::string &id) const;

  // Of the current tool. What cannot be becomes the nearest that can; false:
  // the tool has no such option, or is at work.

  //! Of a pair the other one goes along where this one passes it. While it
  //! is dragged there is no undo of the steps, for the tools that have one.
  bool setNumber(const std::string &id, double number, bool isSecond = false,
                 bool isDragging = false);
  bool setOn(const std::string &id, bool isOn);
  bool choose(const std::string &id, int choice);
  bool setText(const std::string &id, const std::wstring &text);

  //! Looks at them again.
  void update();

private:
  ShellApplication &m_app;
  std::function<void(Change)> m_changed;
  std::vector<ShellToolOption> m_options;
  int m_listener;

  TProperty *property(const std::string &id) const;
  void wasSet(TProperty &property, bool isDragging);
};

#endif
