#include "toonz/tclipboard.h"
#include "toonz/strokesdata.h"
#include "toonz/rasterimagedata.h"

TClipboardData::~TClipboardData() {}

//-----------------------------------------------------------------------------

namespace {

class DefaultClipboard final : public TClipboard {
  std::unique_ptr<TClipboardData> m_data;

public:
  const TClipboardData *data() const override { return m_data.get(); }
  void setData(std::unique_ptr<TClipboardData> data) override {
    m_data = std::move(data);
  }
  std::unique_ptr<StrokesData> transferredStrokes() const override {
    return nullptr;
  }
  std::unique_ptr<RasterImageData> transferredDrawing() const override {
    return nullptr;
  }
  TRasterP image() const override { return TRasterP(); }
};

TClipboard *installedClipboard = nullptr;

}  // namespace

//-----------------------------------------------------------------------------

TClipboard *TClipboard::instance() {
  static DefaultClipboard defaultClipboard;
  return installedClipboard ? installedClipboard : &defaultClipboard;
}

//-----------------------------------------------------------------------------

void TClipboard::install(TClipboard *clipboard) {
  installedClipboard = clipboard;
}
