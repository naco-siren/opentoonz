// The text service's registry (ttextservice.h, step 18b of
// doc/nexttoonz_core_noqt.md). The desktop's service is Qt's, in
// tnzqt/ttextservice_qt.cpp.

#include "ttextservice.h"

#include <atomic>

namespace {
std::atomic<TTextService::Service *> current{nullptr};
}  // namespace

TTextService::Image::~Image() {}
TTextService::Painter::~Painter() {}
TTextService::Service::~Service() {}

TTextService::Service *TTextService::service() { return current.load(); }

TTextService::Service *TTextService::setService(Service *service) {
  return current.exchange(service);
}
