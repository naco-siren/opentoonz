// Third-party fx plugins, through the calls the programs make
// (fxplugins/pluginloader.h): what is loaded, the fxs with their parameters, a
// save and a load, their pictures. Pinned with the host as it was before step
// 21f of doc/nexttoonz_core_noqt.md. Their menu entries and the pages of their
// settings are toonzqt's: test_plugin_pages.cpp.

#include "plugin_test_env.h"

#include "tdoubleparam.h"
#include "tnotanimatableparam.h"
#include "tparamcontainer.h"
#include "tparamset.h"
#include "traster.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "tspectrumparam.h"
#include "tstream.h"
#include "tthreadmessage.h"
#include "ttonecurveparam.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <sstream>
#include <thread>
#include <vector>

namespace {

std::string text(const std::wstring &s) {
  return toUtf8AsQString(s);
}

std::string read(const std::string &path) {
  std::ifstream f(path);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

// Without the range of whole numbers for a copy: TIntParam's copy
// constructor does not set it (known issue 118)
std::string describe(TParam *param, bool copy = false) {
  std::ostringstream s;
  double a, b, c;
  int i, j;
  if (auto *p = dynamic_cast<TDoubleParam *>(param)) {
    s << "double " << p->getDefaultValue();
    if (p->getValueRange(a, b, c)) s << " in " << a << ".." << b;
    s << " measure '" << p->getMeasureName() << "'";
  } else if (auto *p = dynamic_cast<TRangeParam *>(param)) {
    s << "range { " << describe(p->getMin().getPointer()) << "; "
      << describe(p->getMax().getPointer()) << " }";
  } else if (auto *p = dynamic_cast<TPointParam *>(param)) {
    s << "point { " << describe(p->getX().getPointer()) << "; "
      << describe(p->getY().getPointer()) << " }";
  } else if (auto *p = dynamic_cast<TPixelParam *>(param)) {
    const TPixel32 v = p->getDefaultValue();
    s << "color " << int(v.r) << "," << int(v.g) << "," << int(v.b) << ","
      << int(v.m);
  } else if (auto *p = dynamic_cast<TIntEnumParam *>(param)) {
    s << "enum " << p->getValue() << " of";
    for (i = 0; i < p->getItemCount(); ++i) {
      std::string caption;
      p->getItem(i, j, caption);
      s << " " << j << "=" << caption;
    }
  } else if (auto *p = dynamic_cast<TIntParam *>(param)) {
    s << "int " << p->getValue() << " default " << p->getDefaultValue();
    if (!copy && p->getValueRange(i, j)) s << " in " << i << ".." << j;
  } else if (auto *p = dynamic_cast<TBoolParam *>(param)) {
    s << "bool " << p->getValue() << " default " << p->getDefaultValue();
  } else if (auto *p = dynamic_cast<TStringParam *>(param)) {
    s << "string '" << text(p->getValue()) << "' default '"
      << text(p->getDefaultValue()) << "'";
  } else if (auto *p = dynamic_cast<TSpectrumParam *>(param)) {
    s << "spectrum";
    for (i = 0; i < p->getKeyCount(); ++i) {
      const TSpectrum::ColorKey k = p->getValue(0).getKey(i);
      s << " " << k.first << "=" << int(k.second.r) << "," << int(k.second.g)
        << "," << int(k.second.b) << "," << int(k.second.m);
    }
  } else if (auto *p = dynamic_cast<TToneCurveParam *>(param)) {
    s << "tone curve";
    for (const TPointD &q : p->getPoints(0)) s << " " << q.x << "," << q.y;
  } else
    s << "?";
  return s.str();
}

std::string describe(TFx *fx, bool copy = false) {
  std::ostringstream s;
  s << "type " << fx->getFxType() << " name '" << text(fx->getName())
    << "' plugin " << fx->getPluginId() << " zerary " << fx->isZerary()
    << "\n";
  for (int i = 0; i < fx->getInputPortCount(); ++i)
    s << "  port " << fx->getInputPortName(i) << "\n";
  for (int i = 0; i < fx->getParams()->getParamCount(); ++i) {
    TParam *p = fx->getParams()->getParam(i);
    s << "  param " << fx->getParams()->getParamName(i) << " = '"
      << p->getUILabel() << "' '" << p->getDescription() << "': "
      << describe(p, copy) << "\n";
  }
  return s.str();
}

std::string saved(TFx *fx, const std::string &name) {
  const TFilePath path = nexttoonz_test::makeScratchDir(name) + "fx.xml";
  {
    TOStream os(path, false);
    os << fx;
  }
  return read(::to_string(path.getWideString()));
}

// A picture that fills 200 x 150
class SourceFx final : public TRasterFx {
  FX_DECLARATION(SourceFx)
public:
  bool doGetBBox(double, TRectD &box, const TRenderSettings &rs) override {
    box = rs.m_affine * TRectD(-100, -75, 100, 75);
    return true;
  }
  bool canHandle(const TRenderSettings &, double) override { return true; }
  std::string getAlias(double frame, const TRenderSettings &) const override {
    return "pluginTestSource" + std::to_string(frame);
  }
  std::string getPluginId() const override { return std::string(); }
  void doCompute(TTile &tile, double frame, const TRenderSettings &) override {
    TRaster32P ras = tile.getRaster();
    if (!ras) return;
    for (int y = 0; y < ras->getLy(); ++y) {
      TPixel32 *p = ras->pixels(y);
      for (int x = 0; x < ras->getLx(); ++x, ++p) {
        const int gx = x + (int)tile.m_pos.x, gy = y + (int)tile.m_pos.y;
        const int m = gx > 10 ? 255 : 128;
        *p = TPixel32(((gx * 7 + (int)frame * 13) & 255) * m / 255,
                      ((gy * 5) & 255) * m / 255, ((gx ^ gy) & 255) * m / 255,
                      m);
      }
    }
  }
};

class Port final : public TRenderPort {
public:
  TRasterP m_ras;
  std::atomic<bool> m_done{false};
  void onRenderRasterCompleted(const RenderData &rd) override {
    m_ras = rd.m_rasA ? rd.m_rasA->clone() : TRasterP();
  }
  void onRenderFinished(bool) override { m_done = true; }
};

std::string rendered(TFx *fx, double frame, const TAffine &affine) {
  TRenderer renderer(1);
  Port port;
  port.setRenderArea(TRectD(-96, -72, 96, 72));
  renderer.addPort(&port);
  TRenderSettings rs;
  rs.m_bpp    = 32;
  rs.m_affine = affine;
  TFxPair pair;
  pair.m_frameA = TRasterFxP(dynamic_cast<TRasterFx *>(fx));
  auto *rds     = new std::vector<TRenderer::RenderData>;
  rds->push_back(TRenderer::RenderData(frame, rs, pair));
  renderer.startRendering(rds);
  std::atomic<bool> stop(false);
  std::thread waker([&stop] {
    while (!stop) {
      std::this_thread::sleep_for(std::chrono::milliseconds(20));
      TThread::mainThreadDispatcher()->post([] {});
    }
  });
  TThread::mainThreadDispatcher()->waitUntil(
      [&] { return port.m_done.load(); });
  stop = true;
  waker.join();
  renderer.removePort(&port);

  TRaster32P ras = port.m_ras;
  if (!ras) return "nothing";
  unsigned long long h = 1469598103934665603ull;
  long opaque = 0, sum = 0;
  for (int y = 0; y < ras->getLy(); ++y) {
    const TPixel32 *p = ras->pixels(y);
    for (int x = 0; x < ras->getLx(); ++x, ++p) {
      opaque += p->m != 0;
      sum += p->r + p->g + p->b;
      for (unsigned char v : {p->r, p->g, p->b, p->m})
        h = (h ^ v) * 1099511628211ull;
    }
  }
  char t[96];
  std::snprintf(t, sizeof t, "%016llx (%ld not transparent, sum %ld)", h,
                opaque, sum);
  return t;
}

}  // namespace

FX_IDENTIFIER(SourceFx, "nexttoonzPluginTestSourceFx")

// Known issue 113: the host went on with a plugin that had reported a failure,
// and setup() got an interface already freed.
TEST_F(PluginHost, PluginThatCannotStartIsLeftOut) {
  EXPECT_EQ(read(failingLog()), "init\n");
  EXPECT_EQ(create("failing.plugin"), nullptr);
}

TEST_F(PluginHost, FxsAndTheirParameters) {
  std::string s;
  for (const char *id : kIds) {
    TFxP fx = create(id);
    ASSERT_TRUE(fx) << id;
    s += describe(fx.getPointer());
    // a copy has the same
    TFxP copy = fx->clone(false);
    EXPECT_EQ(describe(copy.getPointer(), true),
              describe(fx.getPointer(), true));
  }
  nexttoonz_test::expectPinnedText("plugins", "params", s);
  EXPECT_EQ(create("no such plugin"), nullptr);
}

TEST_F(PluginHost, SavedAndLoaded) {
  std::string s;
  for (const char *id : kIds) {
    TFxP fx = create(id);
    ASSERT_TRUE(fx) << id;
    if (auto *p = dynamic_cast<TDoubleParam *>(
            fx->getParams()->getParam("first")))
      p->setValue(3, 0.5);
    const std::string once = saved(fx.getPointer(), "once");
    s += "--- " + std::string(id) + "\n" + once;

    const TFilePath path =
        nexttoonz_test::makeScratchDir("again") + "fx.xml";
    std::ofstream(::to_string(path.getWideString())) << once;
    TIStream is(path);
    TPersist *p = nullptr;
    is >> p;
    TFxP loaded = dynamic_cast<TFx *>(p);
    ASSERT_TRUE(loaded) << id;
    EXPECT_EQ(saved(loaded.getPointer(), "twice"), once);
    EXPECT_EQ(describe(loaded.getPointer()), describe(fx.getPointer()));
  }
  nexttoonz_test::expectPinnedText("plugins", "saved", s);
}

TEST_F(PluginHost, Pictures) {
  TFxP source = new SourceFx;
  const std::pair<const char *, TAffine> views[] = {
      {"as it is", TAffine()},
      {"half", TScale(0.5)},
      {"turned", TRotation(30) * TScale(1.25)}};
  std::string s;
  for (const char *id : kIds) {
    TFxP fx = create(id);
    ASSERT_TRUE(fx) << id;
    for (int i = 0; i < fx->getInputPortCount(); ++i)
      fx->getInputPort(i)->setFx(source.getPointer());
    for (auto &view : views)
      for (double frame : {0.0, 5.0})
        s += std::string(id) + ", " + view.first + ", frame " +
             std::to_string((int)frame) + ": " +
             rendered(fx.getPointer(), frame, view.second) + "\n";
  }
  nexttoonz_test::expectPinnedText("plugins", "pictures", s);
}
