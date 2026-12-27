#include "tools/toolservices.h"

#include "typetool.h"

TToolServices::~TToolServices() {}

void TToolServices::ask(const std::wstring &, const std::vector<std::wstring> &,
                        int, std::function<void(int)> answer) {
  answer(0);
}

void TToolServices::askRemembered(const RememberedQuestion &,
                                  std::function<void(int, bool)> answer) {
  answer(0, false);
}

void TToolServices::choose(const std::vector<std::wstring> &, int,
                           std::function<void(int)> answer) {
  answer(-1);
}

std::unique_ptr<TypeToolWindow> TToolServices::makeTypeToolWindow(TypeTool &) {
  return nullptr;
}

//-----------------------------------------------------------------------------

namespace {
TToolServices *installedServices = nullptr;
}

TToolServices *TToolServices::instance() {
  static TToolServices *none = new TToolServices;  // never destroyed
  return installedServices ? installedServices : none;
}

void TToolServices::install(TToolServices *services) {
  installedServices = services;
}
