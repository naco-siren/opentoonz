// Fx placeholders (include/stdfx/fxplaceholder.h): step 19e of
// doc/nexttoonz_core_noqt.md.

#include "stdfx/fxplaceholder.h"

#include "stdfx.h"

#include "tfxparam.h"
#include "tmessage.h"
#include "tpersist.h"
#include "trasterfx.h"
#include "trenderer.h"
#include "tstream.h"
#include "ttranslatabletext.h"

#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

namespace {

// The fx types that may be missing: zerary or not, as the real ones.
struct Missing {
  const char* id;  // the tag, or its beginning when prefix
  bool prefix;
  bool zerary;
};
const Missing kMissing[] = {
    // the shader fxs, declared at run time from the interfaces in
    // library/shaders, all zerary (ShaderFx): those whose interface is not
    // there, and without OpenGL those that are not NextToonz's own
    {"SHADER_", true, true},
    // OpenCV's, where there is none
    {"STD_iwa_BloomFx", false, false},
    {"STD_naru_LazyBrushFx", false, false},
};

//------------------------------------------------------------------------------

// Once in each render, for each fx type left out.
void reportInRender(const std::string& fxType) {
  static std::mutex mutex;
  static std::map<unsigned long, std::set<std::string>> reported;
  const unsigned long renderId = TRenderer::renderId();
  {
    std::lock_guard<std::mutex> lock(mutex);
    if (!reported[renderId].insert(fxType).second) return;
    while (reported.size() > 16) reported.erase(reported.begin());
  }
  reportWarning(TTranslatableText(
                    "FxPlaceholder",
                    QT_TRANSLATE_NOOP("FxPlaceholder",
                                      "An effect of type %1 was left out: this "
                                      "program does not have it.")),
                {TTranslatableText::untranslated(fxType)});
}

//------------------------------------------------------------------------------

class PlaceholderDeclaration;

// What every placeholder does, on top of a TRasterFx or a TZeraryFx.
template <class Base>
class Placeholder final : public Base {
  const PlaceholderDeclaration* m_declaration;
  // the "params" tag's content, as in the file
  std::string m_rawParams;
  bool m_hasRawParams = false;
  // the ports the scene named, in its order
  std::vector<std::unique_ptr<TRasterFxPort>> m_ports;

public:
  explicit Placeholder(const PlaceholderDeclaration* declaration)
      : m_declaration(declaration) {}

  const TPersistDeclaration* getDeclaration() const override;
  std::string getPluginId() const override { return PLUGIN_PREFIX; }

  // Where it would have drawn, so that a render comes to it and it can say
  // that it is left out (an empty box is never computed): everywhere for
  // one without inputs, as the shader fxs, else where its inputs are.
  bool doGetBBox(double frame, TRectD& bBox,
                 const TRenderSettings& info) override {
    if (this->getInputPortCount() == 0) {
      bBox = TConsts::infiniteRectD;
      return true;
    }
    bBox = TRectD();
    for (int p = 0; p < this->getInputPortCount(); ++p) {
      TRasterFxP input = this->getInputPort(p)->getFx();
      TRectD box;
      if (input && input->doGetBBox(frame, box, info)) bBox += box;
    }
    return !bBox.isEmpty();
  }
  bool canHandle(const TRenderSettings& info, double frame) override {
    return true;
  }
  void doCompute(TTile& tile, double frame,
                 const TRenderSettings& info) override {
    tile.getRaster()->clear();
    reportInRender(this->getFxType());
  }

  TFx* clone(bool recursive) const override {
    Placeholder* fx    = new Placeholder(m_declaration);
    fx->m_rawParams    = m_rawParams;
    fx->m_hasRawParams = m_hasRawParams;
    for (int p = 0; p < this->getInputPortCount(); ++p)
      fx->addPortForLoading(this->getInputPortName(p));
    return TFx::clone(fx, recursive);
  }

protected:
  bool loadRawParams(TIStream& is) override {
    m_rawParams    = is.getRawContent();
    m_hasRawParams = true;
    return true;
  }
  bool saveRawParams(TOStream& os) override {
    if (!m_hasRawParams) return false;
    os.childWithRawContent("params", m_rawParams);
    return true;
  }
  TFxPort* addPortForLoading(const std::string& portName) override {
    std::unique_ptr<TRasterFxPort> port(new TRasterFxPort());
    if (!this->addInputPort(portName, *port)) return nullptr;
    m_ports.push_back(std::move(port));
    return m_ports.back().get();
  }
};

typedef Placeholder<TRasterFx> NormalPlaceholder;
typedef Placeholder<TZeraryFx> ZeraryPlaceholder;

// One for each fx type met, registered under its id (the next scene finds
// it as any other declaration), hidden from the fx browser.
class PlaceholderDeclaration final : public TFxDeclaration {
  bool m_zerary;

public:
  PlaceholderDeclaration(const std::string& id, bool zerary)
      : TFxDeclaration(TFxInfo(id, true)), m_zerary(zerary) {}
  TPersist* create() const override {
    if (m_zerary) return new ZeraryPlaceholder(this);
    return new NormalPlaceholder(this);
  }
};

template <class Base>
const TPersistDeclaration* Placeholder<Base>::getDeclaration() const {
  return m_declaration;
}

//------------------------------------------------------------------------------

std::mutex declarationsMutex;

TPersist* createPlaceholder(const std::string& tagName,
                            const std::string& parentTagName) {
  for (const Missing& m : kMissing) {
    const bool matches =
        m.prefix ? tagName.compare(0, std::strlen(m.id), m.id) == 0 &&
                       tagName.size() > std::strlen(m.id)
                 : tagName == m.id;
    if (!matches) continue;
    // declared once (and kept: declarations live as long as the program)
    std::lock_guard<std::mutex> lock(declarationsMutex);
    TPersist* made = TPersist::create(tagName);
    if (!made) {
      new PlaceholderDeclaration(tagName, m.zerary);
      made = TPersist::create(tagName);
    }
    return made;
  }
  return nullptr;
}

}  // namespace

//------------------------------------------------------------------------------

bool FxPlaceholders::install() {
  return TPersist::setFallbackCreator(&createPlaceholder) != &createPlaceholder;
}

bool FxPlaceholders::isPlaceholder(const TFx* fx) {
  return dynamic_cast<const NormalPlaceholder*>(fx) ||
         dynamic_cast<const ZeraryPlaceholder*>(fx);
}
