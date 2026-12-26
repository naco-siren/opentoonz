// The shader fxs' programs on OpenGL (stdfx/shaderprograms.h): the GLSL files
// their interfaces name. The fx itself is stdfx's.

#include "stdfx/shaderfx.h"

// TnzStdfx includes
#include "stdfx/shadingcontext.h"
#include "flowpaintbrushgl.h"

// TnzBase includes
#include "trenderresourcemanager.h"
#include "trenderer.h"

// TnzCore includes
#include "texception.h"
#include "tthread.h"
#include "tconvert.h"
#include "tfilepath.h"
#include "tfunctorinvoker.h"
#include "tmessage.h"

// Qt includes
#include <QGuiApplication>
#include <QFileInfo>
#include <QMutex>
#include <QOpenGLShaderProgram>
#include <QCoreApplication>
#include <QOffscreenSurface>

// Glew include
#include <GL/glew.h>

// Diagnostics include
// #define DIAGNOSTICS
#ifdef DIAGNOSTICS
#include "diagnostics.h"
#endif

//****************************************************************************
//    Local Namespace  stuff
//****************************************************************************

namespace {

// Classes

struct ContextLocker {
  ShadingContext &m_ctx;
  bool m_locked;

public:
  ContextLocker(ShadingContext &ctx) : m_ctx(ctx), m_locked(false) { relock(); }
  ~ContextLocker() {
    if (m_locked) unlock();
  }

  void relock() {
    assert(!m_locked), m_locked = true;
    m_ctx.makeCurrent();
  }

  void unlock() {
    assert(m_locked), m_locked = false;
    m_ctx.doneCurrent();
  }
};

struct ProgramBinder {
  QOpenGLShaderProgram *m_prog;

public:
  ProgramBinder(QOpenGLShaderProgram *prog) : m_prog(prog) { m_prog->bind(); }
  ~ProgramBinder() {
    glUseProgram(0);  // m_prog->release();
  }
};

struct RectF {
  GLfloat m_val[4];
  RectF(GLfloat x0, GLfloat y0, GLfloat x1, GLfloat y1) {
    m_val[0] = x0, m_val[1] = y0, m_val[2] = x1, m_val[3] = y1;
  }
  RectF(const TRectD &rect) {
    m_val[0] = rect.x0, m_val[1] = rect.y0, m_val[2] = rect.x1,
    m_val[3] = rect.y1;
  }

  operator TRectD() const {
    return TRectD(m_val[0], m_val[1], m_val[2], m_val[3]);
  }
  bool operator==(const RectF &rect) const {
    return (memcmp(m_val, rect.m_val, sizeof(this)) == 0);
  }
};

struct AffineF {
  GLfloat m_val[9];
  operator TAffine() const {
    return TAffine(m_val[0], m_val[3], m_val[6], m_val[1], m_val[4], m_val[7]);
  }
  // Observe that mat3 from GLSL stores elements column-wise; this explains the
  // weird indexing
};

// Functions

inline bool isObsolete(const TFilePath &fp, const QDateTime &lastModified) {
  QFileInfo fInfo(QString::fromStdWString(fp.getWideString()));
  return (lastModified != fInfo.lastModified());
}

}  // namespace

//****************************************************************************
//    ShadingContextManager  definition
//****************************************************************************

class ShadingContextManager final : public QObject {
  mutable QMutex m_mutex;

  std::unique_ptr<ShadingContext> m_shadingContext;
  TAtomicVar m_activeRenderInstances;
  std::unique_ptr<QOffscreenSurface> m_surface;

public:
  ShadingContextManager() {
    /*
The ShadingContext's QGLPixelBuffer must be destroyed *before* the global
QApplication
is. So, we will attach to a suitable parent object whose lifespan is shorter.

FYI - yes, this approach was adopted after a long and PAINFUL wrestling session
with Qt.
Suggestions are welcome as this is a tad beyond ridiculous...
*/

    QObject *mainScopeBoundObject =
        QCoreApplication::instance()->findChild<QObject *>("mainScope");

    assert(thread() ==
           mainScopeBoundObject
               ->thread());  // Parent object must be in the same thread,
    // setParent(mainScopeBoundObject);  // otherwise reparenting fails
    m_surface.reset(new QOffscreenSurface());
    m_surface->create();
    m_shadingContext.reset(new ShadingContext(m_surface.get()));
  }

  static ShadingContextManager *instance() {
    static ShadingContextManager *theManager = new ShadingContextManager;
    return theManager;
  }

  QMutex *mutex() const { return &m_mutex; }

  const ShadingContext &shadingContext() const { return *m_shadingContext; }
  ShadingContext &shadingContext() { return *m_shadingContext; }

  void onRenderInstanceStart() { ++m_activeRenderInstances; }

  void onRenderInstanceEnd() {
    if (--m_activeRenderInstances == 0) {
      QMutexLocker mLocker(&m_mutex);

      // Release the shading context's output buffer
      ::ContextLocker cLocker(*m_shadingContext);
      m_shadingContext->resize(0, 0);

#ifdef DIAGNOSTICS
      DIAGNOSTICS_DUMP("ShaderLogs");
      DIAGNOSTICS_CLEAR;
#endif
    }
  }

  ShadingContext::Support touchSupport() {
    struct {
      ShadingContextManager *m_this;
      ShadingContext::Support support() {
        QMutexLocker mLocker(&m_this->m_mutex);
        ::ContextLocker cLocker(*m_this->m_shadingContext);

        return ShadingContext::support();
      }
    } locals = {this};

    static ShadingContext::Support sup = locals.support();

    static bool sentMsg = false;
    if (!sentMsg) {
      switch (sup) {
      case ShadingContext::NO_PIXEL_BUFFER:
        reportWarning(TTranslatableText(
            "QOpenGLShaderProgram",
            QT_TRANSLATE_NOOP("QOpenGLShaderProgram",
                              "This system configuration does not support "
                              "OpenGL Pixel Buffers. Shader Fxs will not be "
                              "able to render.")));
        break;

      case ShadingContext::NO_SHADERS:
        reportWarning(TTranslatableText(
            "QOpenGLShaderProgram",
            QT_TRANSLATE_NOOP("QOpenGLShaderProgram",
                              "This system configuration does not support "
                              "OpenGL Shader Programs. Shader Fxs will not be "
                              "able to render.")));
        break;
      default:
        break;
      }

      sentMsg = true;
    }

    return sup;
  }

  QOffscreenSurface *getSurface() { return m_surface.get(); }
};

//****************************************************************************
//    ShadingContextManagerDelegate  definition
//****************************************************************************

class MessageCreateContext final : public TThread::Message {
  ShadingContextManager *man;

public:
  MessageCreateContext(ShadingContextManager *ctx) : man(ctx) {}

  void onDeliver() override { man->onRenderInstanceEnd(); }

  TThread::Message *clone() const override {
    return new MessageCreateContext(*this);
  }
};

class SCMDelegate final : public TRenderResourceManager {
  T_RENDER_RESOURCE_MANAGER

  void onRenderInstanceStart(unsigned long id) override {
    ShadingContextManager::instance()->onRenderInstanceStart();
  }

  void onRenderInstanceEnd(unsigned long id) override {
    if (!TThread::isMainThread()) {
      /* tofflinegl のときとは逆で main thread に dispatch する */
      MessageCreateContext(ShadingContextManager::instance()).sendBlocking();
    } else {
      ShadingContextManager::instance()->onRenderInstanceEnd();
    }
  }
};

//-------------------------------------------------------------------

class SCMDelegateGenerator final : public TRenderResourceManagerGenerator {
public:
  SCMDelegateGenerator() : TRenderResourceManagerGenerator(false) {
    /*
Again, this has to do with the manager's lifetime issue.
The SCM must be created in the MAIN THREAD, but NOT BEFORE the
QCoreApplication itself has been created. The easiest way to do so
is scheduling a slot to be executed as soon as event processing starts.
*/

    struct InstanceSCM final : public TFunctorInvoker::BaseFunctor {
      void operator()() override { ShadingContextManager::instance(); }
    };

    TFunctorInvoker::instance()->invokeQueued(new InstanceSCM);
  }

  TRenderResourceManager *operator()() override { return new SCMDelegate; }
};

MANAGER_FILESCOPE_DECLARATION(SCMDelegate, SCMDelegateGenerator)

//****************************************************************************
//    The programs
//****************************************************************************

namespace {

/*!
Returns a compiled shader program against current OpenGL context, and the
last modified date of the associated shader file.
*/
std::pair<QOpenGLShaderProgram *, QDateTime> makeProgram(
    const ShaderInterface::ShaderData &sd, int varyingsCount,
    const GLchar **varyingNames) {
  const QString path = QString::fromStdWString(sd.m_path.getWideString());

  QOpenGLShaderProgram *program = new QOpenGLShaderProgram;
  QOpenGLShader *shader         = new QOpenGLShader(
      sd.m_vertex ? QOpenGLShader::Vertex : QOpenGLShader::Fragment, program);
  if (shader->compileSourceFile(path)) program->addShader(shader);

  // (OpenGL 3.0's, or the extension's on macOS: known issue 15)
  if (varyingsCount > 0)
    ShadingContext::transformFeedbackVaryings(program->programId(),
                                              varyingsCount, varyingNames);
  // NOTE: Since we'll be drawing a single vertex, GL_INTERLEAVED_ATTRIBS is
  // less restrictive than GL_SEPARATE_ATTRIBS.

  program->link();

  return std::make_pair(program, QFileInfo(path).lastModified());
}

//-------------------------------------------------------------------

QOpenGLShaderProgram *touchShaderProgram(const ShaderInterface::ShaderData &sd,
                                         ShadingContext &context,
                                         int varyingsCount,
                                         const GLchar **varyings) {
  typedef std::pair<QOpenGLShaderProgram *, QDateTime> CompiledShader;

  struct locals {
    inline static void logCompilation(QOpenGLShaderProgram *program) {
      // Log shaders - observe that we'll look into the program's *children*,
      // not its
      // shaders. This is necessary as uncompiled shaders are not added to the
      // program.
      const QObjectList &children = program->children();

      int c, cCount = children.size();
      for (c = 0; c != cCount; ++c) {
        if (QOpenGLShader *shader =
                dynamic_cast<QOpenGLShader *>(children[c])) {
          const QString &log = shader->log();
          if (!log.isEmpty())
            reportInfo(TTranslatableText::untranslated(log.toStdString()));
        }
      }

      // ShaderProgram linking logs
      const QString &log = program->log();
      if (!log.isEmpty())
        reportInfo(TTranslatableText::untranslated(log.toStdString()));
    }
  };  // locals

  // ShadingContext& context =
  // ShadingContextManager::instance()->shadingContext();

  CompiledShader cs = context.shaderData(QString::fromStdString(sd.m_name));
  if (!cs.first || isObsolete(sd.m_path, cs.second)) {
    cs = makeProgram(sd, varyingsCount, varyings);
    context.addShaderProgram(QString::fromStdString(sd.m_name), cs.first,
                             cs.second);

    locals::logCompilation(cs.first);
  }

  assert(cs.first);
  return cs.first;
}

//-------------------------------------------------------------------

void bindParameters(QOpenGLShaderProgram *program, const ShaderValues &values) {
  for (const ShaderValue &value : values) {
    const char *name = value.name.c_str();
    const float *v   = value.v;
    switch (value.type) {
    case ShaderInterface::BOOL:
      program->setUniformValue(name, (GLboolean)value.i);
      break;
    case ShaderInterface::FLOAT:
      program->setUniformValue(name, (GLfloat)v[0]);
      break;
    case ShaderInterface::VEC2:
      program->setUniformValue(name, (GLfloat)v[0], (GLfloat)v[1]);
      break;
    case ShaderInterface::INT:
      program->setUniformValue(name, (GLint)value.i);
      break;
    case ShaderInterface::RGBA:
    case ShaderInterface::RGB:
      program->setUniformValue(name, (GLfloat)v[0], (GLfloat)v[1],
                               (GLfloat)v[2], (GLfloat)v[3]);
      break;
    default:
      break;
    }
  }
}

//-------------------------------------------------------------------

QMatrix3x3 toMatrix(const TAffine &aff) {
  const float values[9] = {static_cast<float>(aff.a11),
                           static_cast<float>(aff.a12),
                           static_cast<float>(aff.a13),
                           static_cast<float>(aff.a21),
                           static_cast<float>(aff.a22),
                           static_cast<float>(aff.a23),
                           0.0f,
                           0.0f,
                           1.0f};
  return QMatrix3x3(values);
}

void bindWorldTransform(QOpenGLShaderProgram *program,
                        const TAffine &worldToDst) {
  program->setUniformValue("worldToOutput", toMatrix(worldToDst));
  program->setUniformValue("outputToWorld", toMatrix(worldToDst.inv()));
}

//-------------------------------------------------------------------

const ::RectF infiniteRectF(-(std::numeric_limits<GLfloat>::max)(),
                            -(std::numeric_limits<GLfloat>::max)(),
                            (std::numeric_limits<GLfloat>::max)(),
                            (std::numeric_limits<GLfloat>::max)());

//****************************************************************************
//    GlPrograms
//****************************************************************************

class GlPrograms final : public ShaderPrograms {
public:
  // (where there are no shaders the CPU draws the fxs it can)
  bool handles(const ShaderInterface &si) override {
    return ShadingContextManager::instance()->touchSupport() ==
           ShadingContext::OK;
  }

  bool bbox(const ShaderInterface &si, const ShaderValues &values,
            const std::vector<TRectD> &inputs, TRectD &bbox) override;
  bool inputs(const ShaderInterface &si, const ShaderValues &values,
              const TRectD &output, const TAffine &worldToOutput,
              std::vector<TRectD> &rects,
              std::vector<TAffine> &worldToInput) override;
  void draw(const ShaderInterface &si, const ShaderValues &values,
            const TAffine &worldToOutput,
            const std::vector<ShaderInput> &inputs, int bpp,
            const TRasterP &out) override;
};

//-------------------------------------------------------------------

bool GlPrograms::bbox(const ShaderInterface &si, const ShaderValues &values,
                      const std::vector<TRectD> &inputs, TRectD &bbox) {
  const ShaderInterface::ShaderData &sd = si.bboxShader();
  if (inputs.empty() || !sd.isValid()) return false;

  ShadingContextManager *manager = ShadingContextManager::instance();
  QMutexLocker mLocker(manager->mutex());
  // without transform feedback, the infinite box (known issue 15)
  if (!ShadingContext::hasTransformFeedback()) return false;

  ShadingContext context(manager->getSurface());
  ::ContextLocker cLocker(context);

  // Build the varyings data
  const GLchar *varyingNames[] = {"outputBBox"};
  QOpenGLShaderProgram *prog =
      touchShaderProgram(sd, context, 1, &varyingNames[0]);

  std::vector<RectF> inputBBoxes;
  for (const TRectD &input : inputs)
    inputBBoxes.push_back(input == TConsts::infiniteRectD ? infiniteRectF
                                                          : ::RectF(input));

  ::RectF bboxF(infiniteRectF);
  {
    ProgramBinder progBinder(prog);

    // Bind uniform parameters
    bindParameters(prog, values);

    prog->setUniformValue("infiniteRect", infiniteRectF.m_val[0],
                          infiniteRectF.m_val[1], infiniteRectF.m_val[2],
                          infiniteRectF.m_val[3]);

    prog->setUniformValueArray("inputBBox", inputBBoxes[0].m_val,
                               int(inputBBoxes.size()), 4);

    // Perform transform feedback
    const GLsizeiptr varyingSizes[] = {sizeof(::RectF)};
    GLvoid *bufs[]                  = {bboxF.m_val};

    // nothing written: the infinite box (known issue 15)
    if (!context.transformFeedback(1, varyingSizes, bufs)) return false;
  }

  // Finalize output
  bbox = (bboxF == infiniteRectF) ? TConsts::infiniteRectD : TRectD(bboxF);
  return true;
}

//-------------------------------------------------------------------

bool GlPrograms::inputs(const ShaderInterface &si, const ShaderValues &values,
                        const TRectD &output, const TAffine &worldToOutput,
                        std::vector<TRectD> &rects,
                        std::vector<TAffine> &worldToInput) {
  const ShaderInterface::ShaderData &sd = si.inputPortsShader();
  const int pCount                      = int(rects.size());
  if (pCount == 0 || !sd.isValid()) return false;

  ShadingContextManager *manager = ShadingContextManager::instance();
  QMutexLocker mLocker(manager->mutex());
  if (!ShadingContext::hasTransformFeedback()) return false;

  ShadingContext context(manager->getSurface());
  ::ContextLocker cLocker(context);

  // Unsubscripted varying arrays on transform feedback seems to be
  // unsupported on ATI cards. We have to declare EACH array name - e.g.
  // inputRect[0], intputRect[1], etc..
  std::vector<std::string> varyingStrings;
  for (const char *prefix : {"inputRect", "worldToInput"})
    for (int p = 0; p != pCount; ++p)
      varyingStrings.push_back(std::string(prefix) + "[" + std::to_string(p) +
                               "]");
  std::vector<const GLchar *> varyingNames;
  for (const std::string &name : varyingStrings)
    varyingNames.push_back(name.c_str());

  QOpenGLShaderProgram *prog = touchShaderProgram(
      sd, context, int(varyingNames.size()), &varyingNames[0]);
  ProgramBinder progBinder(prog);

  // Build varying buffers
  std::vector<GLfloat> buf(pCount * (sizeof(RectF) + sizeof(AffineF)) /
                           sizeof(GLfloat));

  // Bind uniform parameters
  bindParameters(prog, values);
  bindWorldTransform(prog, worldToOutput);

  prog->setUniformValue("outputRect", (GLfloat)output.x0, (GLfloat)output.y0,
                        (GLfloat)output.x1, (GLfloat)output.y1);

  // Perform transform feedback
  const GLsizeiptr varyingSizes[] = {
      static_cast<GLsizeiptr>(buf.size() * sizeof(GLfloat))};
  GLvoid *bufs[] = {&buf[0]};

  // when it wrote nothing (known issue 15: the rects were all zero, and the
  // fx black)
  if (!context.transformFeedback(1, varyingSizes, bufs)) return false;

  // Finalize output
  const RectF *rBufBegin(reinterpret_cast<const RectF *>(&buf[0])),
      *rBufEnd(rBufBegin + pCount);
  std::copy(rBufBegin, rBufEnd, &rects[0]);

  const AffineF *aBufBegin(reinterpret_cast<const AffineF *>(rBufEnd)),
      *aBufEnd(aBufBegin + pCount);
  std::copy(aBufBegin, aBufEnd, &worldToInput[0]);
  return true;
}

//-------------------------------------------------------------------

void GlPrograms::draw(const ShaderInterface &si, const ShaderValues &values,
                      const TAffine &worldToOutput,
                      const std::vector<ShaderInput> &inputs, int bpp,
                      const TRasterP &out) {
  struct TexturesStorage {
    ShadingContext &m_ctx;
    std::vector<GLuint> m_texIds;

    TexturesStorage(ShadingContext &ctx) : m_ctx(ctx) {}
    ~TexturesStorage() {
      for (GLuint texId : m_texIds) m_ctx.unloadTexture(texId);
    }
    void load(const TRasterP &ras, GLuint texUnit) {
      if (ras) m_texIds.push_back(m_ctx.loadTexture(ras, texUnit));
    }
  };

  ShadingContextManager *manager = ShadingContextManager::instance();
  QMutexLocker mLocker(
      manager->mutex());  // As GPU access can be considered sequential anyway,
                          // lock the full-scale mutex
  ShadingContext context(manager->getSurface());
  ::ContextLocker cLocker(context);

  QOpenGLFramebufferObjectFormat fmt;
  if (bpp == 64) fmt.setInternalTextureFormat(GL_RGBA16);
  context.resize(out->getLx(), out->getLy(), fmt);

  QOpenGLShaderProgram *program =
      touchShaderProgram(si.mainShader(), context, 0, nullptr);
  ProgramBinder binder(program);

  // Bind parameters and textures
  bindParameters(program, values);
  bindWorldTransform(program, worldToOutput);

  // Setup input data, if any
  TexturesStorage texStorage(context);

  const int pCount = int(inputs.size());
  if (pCount > 0) {
    std::vector<GLint> units(pCount);
    std::vector<QMatrix3x3> outputToInput(pCount);
    std::vector<QMatrix3x3> inputToOutput(pCount);

    for (int p = 0; p != pCount; ++p) {
      units[p]         = p;
      outputToInput[p] = toMatrix(inputs[p].outputToInput);
      inputToOutput[p] = toMatrix(inputs[p].inputToOutput);
    }

    program->setUniformValueArray("inputImage", &units[0], pCount);
    program->setUniformValueArray("outputToInput", &outputToInput[0], pCount);
    program->setUniformValueArray("inputToOutput", &inputToOutput[0], pCount);

    // Load textures
    for (int p = 0; p != pCount; ++p) texStorage.load(inputs[p].raster, p);
  }

#ifdef DIAGNOSTICS
  DIAGNOSTICS_TIMER("Shader Overall Times | " +
                    QString::fromStdString(si.mainShader().m_name));
#endif

  context.draw(out);
}

}  // namespace

//****************************************************************************
//    What the programs call
//****************************************************************************

void initStdFxGl() {
  static GlPrograms thePrograms;
  ShaderPrograms::install(&thePrograms);
  installFlowPaintBrushGl();
}

//-------------------------------------------------------------------

void installShaderFxs(const TFilePath &shadersFolder) {
  QCoreApplication *app = QCoreApplication::instance();
  if (!qobject_cast<QGuiApplication *>(app))
    throw TException(
        "The shader fxs need a QGuiApplication or a QApplication, made before "
        "the engine");
  if (!app->findChild<QObject *>("mainScope")) {
    QObject *scope = new QObject(app);
    scope->setObjectName("mainScope");
  }
  loadShaderInterfaces(shadersFolder);
}
