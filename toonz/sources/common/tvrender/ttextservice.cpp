// The text service's registry (ttextservice.h, step 18b of
// doc/nexttoonz_core_noqt.md): without Qt nothing is built in; with Qt the
// built-in service is Qt's, in ttextservice_qt.cpp.

#include "ttextservice.h"

#include <atomic>

#ifdef QT_GUI_LIB
namespace TTextService {
Service *builtInWithQt();
}
#endif

namespace {

TTextService::Service *builtIn() {
#ifdef QT_GUI_LIB
  return TTextService::builtInWithQt();
#else
  return nullptr;
#endif
}

// nullptr: the built-in one
std::atomic<TTextService::Service *> current{nullptr};

}  // namespace

TTextService::Image::~Image() {}
TTextService::Painter::~Painter() {}
TTextService::Service::~Service() {}

TTextService::Service *TTextService::service() {
  Service *s = current.load();
  return s ? s : builtIn();
}

TTextService::Service *TTextService::setService(Service *service) {
  Service *previous = current.exchange(service);
  return previous ? previous : builtIn();
}
