// The text service's registry (ttextservice.h, step 18b of
// doc/nexttoonz_core_noqt.md): none until a program sets one (the build with
// Qt: TnzQt::installServices()). What Qt's service
// draws is tested against Qt itself in tests/unit/toonzlib_text.

#include <gtest/gtest.h>

#include "tfilepath.h"
#include "ttextservice.h"

namespace {

class NoText final : public TTextService::Service {
public:
  std::wstring defaultFontFamily() const override { return L"none"; }
  TTextService::Rect boundingRect(const TTextService::Font &,
                                  const TTextService::Rect &, int,
                                  const std::wstring &) const override {
    return {};
  }
  TTextService::Metrics metrics(const TTextService::Font&,
                                const std::wstring&) const override {
    return {};
  }
  TTextService::Rect textBounds(const TTextService::Font &,
                                const std::wstring &) const override {
    return {};
  }
  std::wstring fontDescription(const TTextService::Font&) const override {
    return L"";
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
  std::wstring formatDate(long long, bool,
                          const std::string &) const override {
    return L"";
  }
};

}  // namespace

TEST(TextService, OnlyWhatTheProgramSets) {
#ifdef QT_CORE_LIB
  EXPECT_NE(nullptr, TTextService::service());
#else
  EXPECT_EQ(nullptr, TTextService::service());
#endif
}

TEST(TextService, SetAndRestore) {
  TTextService::Service *programs = TTextService::service();
  NoText mine;
  EXPECT_EQ(programs, TTextService::setService(&mine));
  EXPECT_EQ(&mine, TTextService::service());
  EXPECT_EQ(L"none", TTextService::service()->defaultFontFamily());
  EXPECT_EQ(&mine, TTextService::setService(nullptr));
  EXPECT_EQ(nullptr, TTextService::service());
  EXPECT_EQ(nullptr, TTextService::setService(programs));
  EXPECT_EQ(programs, TTextService::service());
}
