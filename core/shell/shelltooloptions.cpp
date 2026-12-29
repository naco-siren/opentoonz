#include "shell/shelltooloptions.h"

#include "tools/tool.h"

#include "tproperty.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

// A tool has one group of options, whatever it is asked for, or two, and is
// not to be asked for a third.
const int kGroups = 2;

std::vector<TPropertyGroup *> groupsOf(TTool *tool) {
  std::vector<TPropertyGroup *> groups;
  for (int i = 0; tool && i < kGroups; ++i)
    if (TPropertyGroup *group = tool->getProperties(i))
      if (groups.empty() || groups[0] != group) groups.push_back(group);
  return groups;
}

class Reader final : public TProperty::Visitor {
  std::vector<ShellToolOption> &m_options;

  ShellToolOption &add(TProperty *p, ShellToolOption::Kind kind) {
    m_options.emplace_back();
    ShellToolOption &o = m_options.back();
    o.id               = p->getName();
    o.label            = p->getUINameW();
    o.kind             = kind;
    return o;
  }
  template <class P>
  ShellToolOption &number(P *p, bool isWhole) {
    ShellToolOption &o = add(p, ShellToolOption::Number);
    o.isWhole          = isWhole;
    o.isLinear         = p->isLinearSlider();
    o.least            = p->getRange().first;
    o.most             = p->getRange().second;
    return o;
  }
  template <class P>
  void single(P *p, bool isWhole) {
    number(p, isWhole).value = p->getValue();
  }
  template <class P>
  void pair(P *p, bool isWhole) {
    ShellToolOption &o = number(p, isWhole);
    o.isPair           = true;
    o.value            = p->getValue().first;
    o.second           = p->getValue().second;
  }

public:
  Reader(std::vector<ShellToolOption> &options) : m_options(options) {}

  void visit(TDoubleProperty *p) override { single(p, false); }
  void visit(TIntProperty *p) override { single(p, true); }
  void visit(TDoublePairProperty *p) override { pair(p, false); }
  void visit(TIntPairProperty *p) override { pair(p, true); }
  void visit(TBoolProperty *p) override {
    add(p, ShellToolOption::Toggle).value = p->getValue();
  }
  void visit(TStringProperty *p) override {
    add(p, ShellToolOption::Text).text = p->getValue();
  }
  void visit(TStyleIndexProperty *p) override {
    add(p, ShellToolOption::Text).text = p->getValue();
  }
  void visit(TEnumProperty *p) override {
    ShellToolOption &o = add(p, ShellToolOption::Choice);
    for (int i = 0; i < p->getCount(); ++i) {
      const std::wstring &name = p->getItems()[i].m_uiName;
      o.choices.push_back(name.empty() ? p->getRange()[i] : name);
    }
    o.value = p->getIndex();
  }
  void visit(TPointerProperty *) override {}  // nothing to show
};

class NumberSetter final : public TProperty::Visitor {
  double m_number;
  bool m_isSecond;

  // the nearest there can be
  template <class T, class P>
  T allowed(P *p) const {
    const double n = std::min(std::max(m_number, double(p->getRange().first)),
                              double(p->getRange().second));
    return T(std::numeric_limits<T>::is_integer ? std::floor(n + 0.5) : n);
  }
  template <class T, class P>
  void setPair(P *p) {
    auto value = p->getValue();
    if (m_isSecond) {
      value.second = allowed<T>(p);
      value.first  = std::min(value.first, value.second);
    } else {
      value.first  = allowed<T>(p);
      value.second = std::max(value.first, value.second);
    }
    p->setValue(value);
    isSet = true;
  }

public:
  bool isSet = false;

  NumberSetter(double number, bool isSecond)
      : m_number(number), m_isSecond(isSecond) {}

  void visit(TDoubleProperty *p) override {
    if (m_isSecond) return;
    p->setValue(allowed<double>(p));
    isSet = true;
  }
  void visit(TIntProperty *p) override {
    if (m_isSecond) return;
    p->setValue(allowed<int>(p));
    isSet = true;
  }
  void visit(TDoublePairProperty *p) override { setPair<double>(p); }
  void visit(TIntPairProperty *p) override { setPair<int>(p); }
  void visit(TBoolProperty *) override {}
  void visit(TStringProperty *) override {}
  void visit(TEnumProperty *) override {}
  void visit(TStyleIndexProperty *) override {}
  void visit(TPointerProperty *) override {}
};

}  // namespace

//=============================================================================
// ShellToolOption
//-----------------------------------------------------------------------------

bool ShellToolOption::isLikeControl(const ShellToolOption &o) const {
  return id == o.id && label == o.label && kind == o.kind &&
         isPair == o.isPair && isWhole == o.isWhole && isLinear == o.isLinear &&
         least == o.least && most == o.most && choices == o.choices;
}

bool ShellToolOption::isLikeValue(const ShellToolOption &o) const {
  return value == o.value && second == o.second && text == o.text;
}

// DoubleValuePairField::value2pos() and pos2value()
// (toonz/sources/toonzqt/doublepairfield.cpp)
double ShellToolOption::placeOf(double number) const {
  if (most <= least) return 0;
  const double v =
      std::min(std::max((number - least) / (most - least), 0.), 1.);
  if (isLinear) return v;
  return v <= 0.02   ? v / 0.04
         : v <= 0.04 ? (v + 0.02) / 0.08
         : v <= 0.1  ? (v + 0.26) / 0.4
                     : (v + 8) / 9;
}

double ShellToolOption::numberAt(double place) const {
  const double x = std::min(std::max(place, 0.), 1.);
  double v       = x;
  if (!isLinear)
    v = x <= 0.5    ? 0.04 * x
        : x <= 0.75 ? -0.02 + 0.08 * x
        : x <= 0.9  ? -0.26 + 0.4 * x
                    : -8 + 9 * x;
  const double number = least + (most - least) * v;
  // no more of it than the two decimals that are shown
  const double steps = isWhole ? 1 : 100;
  return std::min(std::max(std::floor(number * steps + 0.5) / steps, least),
                  most);
}

//=============================================================================
// ShellToolOptions
//-----------------------------------------------------------------------------

ShellToolOptions::ShellToolOptions(ShellApplication &app,
                                   std::function<void(Change)> changed)
    : m_app(app), m_changed(std::move(changed)) {
  m_listener = m_app.getCurrentTool()->addListener(
      [this](ToolHandleCore::Event e, const std::string &) {
        switch (e) {
        case ToolHandleCore::Event::ToolSwitched:
        case ToolHandleCore::Event::ToolChanged:
        case ToolHandleCore::Event::ToolOptionsBoxChanged:
        case ToolHandleCore::Event::ToolComboBoxListChanged:
          update();
          break;
        default:
          break;
        }
      });
  update();
}

ShellToolOptions::~ShellToolOptions() {
  m_app.getCurrentTool()->removeListener(m_listener);
}

const ShellToolOption *ShellToolOptions::find(const std::string &id) const {
  for (const ShellToolOption &o : m_options)
    if (o.id == id) return &o;
  return nullptr;
}

void ShellToolOptions::update() {
  std::vector<ShellToolOption> now;
  Reader reader(now);
  for (TPropertyGroup *group : groupsOf(m_app.getCurrentTool()->getTool()))
    group->accept(reader);
  bool isLike = now.size() == m_options.size(), isSame = true;
  for (size_t i = 0; isLike && i < now.size(); ++i) {
    isLike = now[i].isLikeControl(m_options[i]);
    isSame = isSame && now[i].isLikeValue(m_options[i]);
  }
  if (isLike && isSame) return;
  m_options.swap(now);
  if (m_changed) m_changed(isLike ? Change::Values : Change::Options);
}

//-----------------------------------------------------------------------------

TProperty *ShellToolOptions::property(const std::string &id) const {
  if (m_app.getCurrentTool()->isToolBusy()) return nullptr;
  for (TPropertyGroup *group : groupsOf(m_app.getCurrentTool()->getTool()))
    if (TProperty *p = group->getProperty(id)) return p;
  return nullptr;
}

// ToolOptionSlider::onValueChanged() and the others like it
// (toonz/sources/tnztoolsqt/tooloptionscontrols.cpp)
void ShellToolOptions::wasSet(TProperty &property, bool isDragging) {
  property.notifyListeners();
  m_app.getCurrentTool()->getTool()->onPropertyChanged(property.getName(),
                                                       !isDragging);
  m_app.getCurrentTool()->notifyToolChanged();
  update();
}

bool ShellToolOptions::setNumber(const std::string &id, double number,
                                 bool isSecond, bool isDragging) {
  TProperty *p = property(id);
  if (!p || std::isnan(number)) return false;
  NumberSetter setter(number, isSecond);
  p->accept(setter);
  if (setter.isSet) wasSet(*p, isDragging);
  return setter.isSet;
}

bool ShellToolOptions::setOn(const std::string &id, bool isOn) {
  auto *p = dynamic_cast<TBoolProperty *>(property(id));
  if (!p) return false;
  p->setValue(isOn);
  wasSet(*p, false);
  return true;
}

bool ShellToolOptions::choose(const std::string &id, int choice) {
  auto *p = dynamic_cast<TEnumProperty *>(property(id));
  if (!p || choice < 0 || choice >= p->getCount()) return false;
  p->setIndex(choice);
  wasSet(*p, false);
  return true;
}

bool ShellToolOptions::setText(const std::string &id,
                               const std::wstring &text) {
  TProperty *p = property(id);
  if (auto *string = dynamic_cast<TStringProperty *>(p))
    string->setValue(text);
  else if (auto *style = dynamic_cast<TStyleIndexProperty *>(p))
    style->setValue(text);
  else
    return false;
  wasSet(*p, false);
  return true;
}
