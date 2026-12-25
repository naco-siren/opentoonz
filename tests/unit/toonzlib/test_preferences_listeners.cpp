// What Preferences tells its listeners (step 15d of
// doc/nexttoonz_core_noqt.md): the four signals Preferences emitted as a
// QObject before, now callbacks (the interface gets them back as Qt signals
// from toonzqt's PreferencesSignals). The same events at the same moments
// and in the same order, but for one decided difference (Q15-E 1): "fill
// only the savebox" is told only when its value really changes.
//
// Runs on the Preferences of the test environment (a scratch stuff folder);
// each test puts back what it changed.

#include <gtest/gtest.h>

#include "toonz/preferences.h"

#include <utility>
#include <vector>

namespace {

typedef Preferences::Event Event;

class PreferencesListeners : public ::testing::Test {
protected:
  Preferences *p = Preferences::instance();
  std::vector<std::pair<Event, bool>> heard;
  int id = 0;
  bool fill = false, autosave = false;
  int period = 0;

  void SetUp() override {
    fill     = p->getBoolValue(FillOnlysavebox);
    autosave = p->getBoolValue(autosaveEnabled);
    period   = p->getIntValue(autosavePeriod);
    id = p->addListener([this](Event e, bool v) { heard.emplace_back(e, v); });
  }
  void TearDown() override {
    p->removeListener(id);
    p->setValue(FillOnlysavebox, fill);
    p->setValue(autosaveEnabled, autosave);
    p->setValue(autosavePeriod, period);
  }
};

}  // namespace

TEST_F(PreferencesListeners, FillOnlySaveboxIsToldWhenItChanges) {
  p->setValue(FillOnlysavebox, !fill);
  p->setValue(FillOnlysavebox, !fill);  // the same value: nothing
  p->setValue(FillOnlysavebox, fill, false);  // not saved: still told
  const std::vector<std::pair<Event, bool>> expected = {
      {Event::FillOnlySaveboxChanged, !fill},
      {Event::FillOnlySaveboxChanged, fill}};
  EXPECT_EQ(heard, expected);
}

TEST_F(PreferencesListeners, AutosaveIsToldAsTheSignalsWere) {
  p->setValue(autosaveEnabled, true);
  p->setValue(autosaveEnabled, true);  // told every time, as before
  p->setValue(autosaveEnabled, false);
  p->setValue(autosavePeriod, 7);
  const std::vector<std::pair<Event, bool>> expected = {
      {Event::StartAutoSave, false},
      {Event::StartAutoSave, false},
      {Event::StopAutoSave, false},
      {Event::StopAutoSave, false},
      {Event::StartAutoSave, false},
      {Event::AutoSavePeriodChanged, false}};
  EXPECT_EQ(heard, expected);
}

TEST_F(PreferencesListeners, ARemovedListenerHearsNothing) {
  std::vector<int> calls;
  const int a = p->addListener([&](Event, bool) { calls.push_back(1); });
  const int b = p->addListener([&](Event, bool) { calls.push_back(2); });
  p->setValue(autosaveEnabled, true);
  p->removeListener(a);
  p->setValue(autosaveEnabled, false);
  p->removeListener(b);
  p->setValue(autosaveEnabled, true);
  // in the order they were added
  EXPECT_EQ(calls, (std::vector<int>{1, 2, 2}));
}

// Nothing else is told: the other items have no listeners' events.
TEST_F(PreferencesListeners, OtherItemsTellNothing) {
  const bool zero = p->getBoolValue(show0ThickLines);
  p->setValue(show0ThickLines, !zero);
  p->setValue(show0ThickLines, zero);
  p->setValue(undoMemorySize, p->getIntValue(undoMemorySize));
  EXPECT_TRUE(heard.empty());
}
