// The preferences' changes as Qt signals (preferencessignals.h, step 15d).

#include "toonzqt/preferencessignals.h"

#include "toonz/preferences.h"

PreferencesSignals::PreferencesSignals() {
  Preferences::instance()->addListener(
      [this](Preferences::Event event, bool value) {
        switch (event) {
        case Preferences::Event::StopAutoSave:
          emit stopAutoSave();
          break;
        case Preferences::Event::StartAutoSave:
          emit startAutoSave();
          break;
        case Preferences::Event::AutoSavePeriodChanged:
          emit autoSavePeriodChanged();
          break;
        case Preferences::Event::FillOnlySaveboxChanged:
          emit fillOnlySaveboxChanged(value);
          break;
        }
      });
}

PreferencesSignals *PreferencesSignals::instance() {
  static PreferencesSignals *signals_ = new PreferencesSignals();
  return signals_;
}
