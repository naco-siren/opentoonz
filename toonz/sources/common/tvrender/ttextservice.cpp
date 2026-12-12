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

// what none() points to; never called
class NoService final : public TTextService::Service {
public:
  std::wstring defaultFontFamily() const override { return std::wstring(); }
  TTextService::Rect boundingRect(const TTextService::Font &,
                                  const TTextService::Rect &, int,
                                  const std::wstring &) const override {
    return {};
  }
  TTextService::Metrics metrics(const TTextService::Font&,
                                const std::wstring&) const override {
    return {};
  }
  std::wstring fontDescription(const TTextService::Font&) const override {
    return std::wstring();
  }
  int fontPixelSize(const TTextService::Font&) const override { return -1; }
  std::unique_ptr<TTextService::Image> readImage(
      const TFilePath &) const override {
    return nullptr;
  }
  std::unique_ptr<TTextService::Painter> paintOn(const TRaster32P &,
                                                 bool) const override {
    return nullptr;
  }
  std::wstring formatDate(long long, bool, const std::string &) const override {
    return std::wstring();
  }
};

}  // namespace

TTextService::Image::~Image() {}
TTextService::Painter::~Painter() {}
TTextService::Service::~Service() {}

TTextService::Service *TTextService::none() {
  static NoService marker;
  return &marker;
}

TTextService::Service *TTextService::service() {
  Service *s = current.load();
  if (s == none()) return nullptr;
  return s ? s : builtIn();
}

TTextService::Service *TTextService::setService(Service *service) {
  Service *previous = current.exchange(service);
  return previous ? previous : builtIn();
}
