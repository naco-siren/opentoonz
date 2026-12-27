#pragma once

#include "tools/toolservices.h"

// What the tools ask of the interface, with AppKit's own panels and menus. The
// rest has the answers of a shell that has none: no icons of levels, no
// pictures of cursors, no window of the type tool, no brushes to save.
class NTToolServices final : public TToolServices {
public:
  void ask(const std::wstring &question,
           const std::vector<std::wstring> &buttons, int defaultButton,
           std::function<void(int button)> answer) override;
  void askRemembered(
      const RememberedQuestion &question,
      std::function<void(int button, bool remember)> answer) override;
  void choose(const std::vector<std::wstring> &items, int current,
              std::function<void(int item)> answer) override;
  void warn(const std::wstring &title, const std::wstring &text) override;
};
