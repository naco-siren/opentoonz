

// Tnz6 includes
#include "appengine.h"
#include "tapp.h"
#include "mainwindow.h"
#include "formatsettingspopups.h"
#include "fileviewerpopup.h"
#include "flipbook.h"
#include "filebrowsermodel.h"
#include "previewfxmanager.h"

// TnzQt includes
#include "toonzqt/menubarcommand.h"
#include "toonzqt/dvdialog.h"
#include "toonzqt/gutil.h"

// TnzLib includes
#include "toonz/preferences.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandle.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandle.h"
#include "toonz/fxdag.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/tcamera.h"
#include "toonz/sceneproperties.h"
#include "toonz/onionskinmask.h"
#include "toonz/observer.h"
#include "toonz/multimediarenderer.h"
#include "toonz/renderframes.h"
#include "toutputproperties.h"

// The engine
#include "engine/ntrenderjob.h"
#include "engine/ntscene.h"
#include "engine/ntsceneaccess.h"

// TnzBase includes
#include "tenv.h"
#include "trenderer.h"
#include "trasterfx.h"

// TnzCore includes
#include "tsystem.h"
#include "tiio.h"
#include "trop.h"
#include "tconvert.h"
#include "tfiletype.h"
#include "timagecache.h"
#include "tthreadmessage.h"

// Qt includes
#include <QObject>
#include <QDesktopServices>
#include <QUrl>
#include <QRegularExpression>  // Added to replace QRegExp

#include <memory>
#include <string>

//---------------------------------------------------------

namespace {

#include "bravomark.h"

TRaster32P loadLight() {
  static TRaster32P ras(137, 48);
  static bool filled = false;

  if (filled) return ras;

  filled = true;

  ras->lock();

  UINT *pix = (UINT *)ras->getRawData();
  int count = 0;
  for (UINT i = 0; i < 5888; i += 2)
    for (UINT j = 0; j < lightmark137x48[i]; j++, pix++) {
      *pix = lightmark137x48[i + 1];
      if (*pix != 0) {
        TPixel32 *col = (TPixel32 *)pix;
        col->r        = troundp(0.85 * col->r);
        col->g        = troundp(0.85 * col->g);
        col->b        = troundp(0.85 * col->b);
        col->m        = troundp(0.85 * col->m);
      }
      count++;
    }

  ras->unlock();

  assert(count == 137 * 48);

  return ras;
}

}  // namespace

//---------------------------------------------------------

//=========================================================

class OnRenderCompleted final : public TThread::Message {
  TFilePath m_fp;
  bool m_error, m_view;

public:
  OnRenderCompleted(const TFilePath &fp, bool error, bool view)
      : m_fp(fp), m_error(error), m_view(view) {}

  TThread::Message *clone() const override {
    return new OnRenderCompleted(*this);
  }

  void onDeliver() override {
    if (m_error) {
      m_error = false;
      DVGui::error(
          QObject::tr("There was an error saving frames for the %1 level.")
              .arg(QString::fromStdWString(
                  m_fp.withoutParentDir().getWideString())));
    }

    bool isPreview = (m_fp.getType() == "noext");

    TImageCache::instance()->remove(::to_string(m_fp.getWideString() + L".0"));
    TNotifier::instance()->notify(TSceneNameChange());

    if (!m_view) return;
    if (Preferences::instance()->isGeneratedMovieViewEnabled()) {
      if (!isPreview && (Preferences::instance()->isDefaultViewerEnabled()) &&
          (m_fp.getType() == "mov" || m_fp.getType() == "avi" ||
           m_fp.getType() == "3gp" || m_fp.getType() == "mp4" ||
           m_fp.getType() == "gif" || m_fp.getType() == "webm")) {
        QString name = QString::fromStdString(m_fp.getName());
        int index;
        if ((index = name.indexOf("#RENDERID")) != -1)
          m_fp = m_fp.withName(name.left(index).toStdWString());

        if (!TSystem::showDocument(m_fp)) {
          QString msg(QObject::tr("It is not possible to display the file %1: "
                                  "no player associated with its format")
                          .arg(QString::fromStdWString(
                              m_fp.withoutParentDir().getWideString())));
          DVGui::warning(msg);
        }

      }

      else {
        int r0, r1, step;
        TApp *app         = TApp::instance();
        ToonzScene *scene = app->getCurrentScene()->getScene();
        TOutputProperties &outputSettings =
            isPreview ? *scene->getProperties()->getPreviewProperties()
                      : *scene->getProperties()->getOutputProperties();
        outputSettings.getRange(r0, r1, step);
        const TRenderSettings rs = outputSettings.getRenderSettings();
        if (r0 == 0 && r1 == -1) r0 = 0, r1 = scene->getFrameCount() - 1;

        double timeStretchFactor =
            isPreview
                ? 1.0
                : (double)outputSettings.getRenderSettings().m_timeStretchTo /
                      outputSettings.getRenderSettings().m_timeStretchFrom;

        r0 = tfloor(r0 * timeStretchFactor);
        r1 = tceil((r1 + 1) * timeStretchFactor) - 1;

        TXsheet::SoundProperties *prop = new TXsheet::SoundProperties();
        prop->m_frameRate              = outputSettings.getFrameRate();
        TSoundTrack *snd =
            app->getCurrentXsheet()->getXsheet()->makeSound(prop);
        // keeps ffmpeg files from being previewed until import is fixed
        if (m_fp.getType() != "mp4" && m_fp.getType() != "webm" &&
            m_fp.getType() != "gif" && m_fp.getType() != "spritesheet") {
          if (outputSettings.getRenderSettings().m_stereoscopic) {
            assert(!isPreview);
            ::viewFile(m_fp.withName(m_fp.getName() + "_l"), r0 + 1, r1 + 1,
                       step, isPreview ? std::max(1, rs.m_shrinkX) : 1, snd, 0,
                       false, true);
            ::viewFile(m_fp.withName(m_fp.getName() + "_r"), r0 + 1, r1 + 1,
                       step, isPreview ? std::max(1, rs.m_shrinkX) : 1, snd, 0,
                       false, true);
          } else
            ::viewFile(m_fp, r0 + 1, r1 + 1, step,
                       isPreview ? std::max(1, rs.m_shrinkX) : 1, snd, 0, false,
                       true);
        }
      }
    }
  }
};

//=========================================================

class RenderCommand {
  int m_r0, m_r1, m_step;
  TFilePath m_fp;
  RenderFrames m_frames;  // what is rendered, but for a preview
  TDimension m_oldCameraRes;

  int m_multimediaRender;

public:
  RenderCommand()
      : m_r0(0)
      , m_r1(-1)
      , m_step(1)
      , m_oldCameraRes(0, 0)
      , m_multimediaRender(0) {
    setCommandHandler("MI_Render", this, &RenderCommand::onRender);
    setCommandHandler("MI_FastRender", this, &RenderCommand::onFastRender);
    setCommandHandler("MI_Preview", this, &RenderCommand::onPreview);
  }

  bool init(bool isPreview);  // true if r0<=r1
  void rasterRender(bool isPreview);
  void multimediaRender();
  void onRender();
  void onFastRender();
  void onPreview();
  void doRender(bool isPreview);
};

RenderCommand renderCommand;

//---------------------------------------------------------

bool RenderCommand::init(bool isPreview) {
  ToonzScene *scene       = TApp::instance()->getCurrentScene()->getScene();
  TSceneProperties *sprop = scene->getProperties();
  /*-- Get settings for Preview/Render respectively --*/
  TOutputProperties &outputSettings = isPreview ? *sprop->getPreviewProperties()
                                                : *sprop->getOutputProperties();
  outputSettings.getRange(m_r0, m_r1, m_step);
  /*-- For whole scene rendering, set m_r1 to scene length --*/
  if (!clampRenderRange(m_r0, m_r1, scene->getFrameCount())) {
    DVGui::warning(QObject::tr(
        "The command cannot be executed because the scene is empty."));
    return false;
    // throw TException("empty scene");
    // non so perche', ma termina il programma
    // nonostante il try all'inizio
  }

  // Initialize the preview case

  /*TRenderSettings rs = sprop->getPreviewProperties()->getRenderSettings();
TRenderSettings rso = sprop->getOutputProperties()->getRenderSettings();
rs.m_stereoscopic=true;
rs.m_stereoscopicShift=0.05;
rso.m_stereoscopic=true;
rso.m_stereoscopicShift=0.05;
sprop->getPreviewProperties()->setRenderSettings(rs);
sprop->getOutputProperties()->setRenderSettings(rso);*/

  if (isPreview) {
    // (the PreviewFxManager takes its frames from the preview settings)
    m_multimediaRender = 0;
    return true;
  }

  // Full render case

  // Read the output filepath
  TFilePath fp = outputSettings.getPath();

  // you cannot render an untitled scene to scene folder
  if (scene->isUntitled() && TFilePath("$scenefolder").isAncestorOf(fp)) {
    DVGui::warning(
        QObject::tr("The scene is not yet saved and the output destination is "
                    "set to $scenefolder.\nSave the scene first."));
    return false;
  }

  /*-- If the filename is not specified, use the scene name as the output
   * filename --*/
  if (fp.getWideName() == L"")
    fp = fp.withName(scene->getScenePath().getName());
  /*-- For raster images, add frame numbers to the filename --*/
  if (TFileType::getInfo(fp) == TFileType::RASTER_IMAGE ||
      fp.getType() == "pct" || fp.getType() == "pic" ||
      fp.getType() == "pict")  // pct is a "level" format (has quicktime
                               // settings) but consists of multiple frames
    fp = fp.withFrame(TFrameId::EMPTY_FRAME);
  fp = scene->decodeFilePath(fp);
  if (!TFileStatus(fp.getParentDir()).doesExist()) {
    try {
      TFilePath parent = fp.getParentDir();
      TSystem::mkDir(parent);
      DvDirModel::instance()->refreshFolder(parent.getParentDir());
    } catch (TException &e) {
      DVGui::warning(
          QObject::tr("It is not possible to create folder : %1")
              .arg(QString::fromStdString(::to_string(e.getMessage()))));
      return false;
    } catch (...) {
      DVGui::warning(QObject::tr("It is not possible to create a folder."));
      return false;
    }
  }
  m_fp = fp;

  // Retrieve camera infos
  const TCamera *camera =
      isPreview ? scene->getCurrentPreviewCamera() : scene->getCurrentCamera();
  TDimension cameraSize = camera->getRes();
  TPointD cameraDpi     = camera->getDpi();

  // Retrieve render interval/step/times
  double stretchTo = (double)outputSettings.getRenderSettings().m_timeStretchTo;
  double stretchFrom =
      (double)outputSettings.getRenderSettings().m_timeStretchFrom;

  m_frames =
      applicationRenderFrames(m_r0, m_r1, m_step, stretchFrom, stretchTo);

  // Update the multimedia render switch
  m_multimediaRender = outputSettings.getMultimediaRendering();

  return true;
}

//===================================================================

// What a render through the engine needs while it runs. The scene is the
// application's, which goes on being edited.
struct EngineRender {
  std::unique_ptr<nt::Scene> m_scene;
  std::unique_ptr<nt::RenderJob> m_job;  // deleted before the scene

  // Throws a TException
  EngineRender(ToonzScene *scene, const TFilePath &fp) {
    nt::Status status;
    m_scene.reset(nt::SceneAccess::adopt(appEngine(), scene, &status));
    if (m_scene)
      m_job.reset(m_scene->newRenderJob(
          ::to_string(fp.getWideString()).c_str(), &status));
    if (!m_job) throw TException(status.message());
    m_job->setWay(nt::RenderWay::application);
  }

  // Throws a TException, but for what has a message of its own here: false.
  bool start() {
    const nt::Status status = m_job->start();
    if (status.code() == nt::Code::badInput) {
      QString msg(
          QObject::tr("The resolution of the output camera does not fit with "
                      "the options chosen for the output file format."));
      DVGui::warning(msg);
      return false;
    }
    if (!status.ok()) throw TException(status.message());
    return true;
  }
};

//===================================================================

class RenderListener final : public DVGui::ProgressDialog {
  QString m_progressBarString;
  int m_frameCounter, m_totalFrames;

  class Message final : public TThread::Message {
    RenderListener *m_pb;
    int m_frame;
    QString m_labelText;

  public:
    Message(RenderListener *pb, int frame, const QString &labelText)
        : TThread::Message()
        , m_pb(pb)
        , m_frame(frame)
        , m_labelText(labelText) {}
    TThread::Message *clone() const override { return new Message(*this); }
    void onDeliver() override {
      if (m_frame == -2) {
        m_pb->setLabelText(
            QObject::tr("Finalizing render, please wait.", "RenderListener"));
        // Set busy indicator to progress bar
        m_pb->setMinimum(0);
        m_pb->setMaximum(0);
        m_pb->setValue(0);
      } else if (m_frame == -1)
        m_pb->hide();
      else {
        m_pb->setLabelText(
            QObject::tr("Rendering frame %1 / %2", "RenderListener")
                .arg(m_frame)
                .arg(m_labelText));
        m_pb->setValue(m_frame);
      }
    }
  };

public:
  RenderListener(const TFilePath &path, int steps, bool isPreview)
      : DVGui::ProgressDialog(
            QObject::tr("Precomputing %1 Frames", "RenderListener").arg(steps) +
                ((isPreview) ? ""
                             : QObject::tr(" of %1", "RenderListener")
                                   .arg(toQString(path))),
            QObject::tr("Cancel"), 0, steps, TApp::instance()->getMainWindow())
      , m_frameCounter(0) {
#ifdef MACOSX
    // Modal dialogs seem to be preventing the execution of
    // Qt::BlockingQueuedConnections on MAC...!
    setModal(false);
#else
    setWindowModality(Qt::ApplicationModal);
#endif
    setWindowFlags(Qt::Dialog | Qt::WindowTitleHint | Qt::CustomizeWindowHint);
    m_progressBarString =
        QString::number(steps) +
        ((isPreview)
             ? ""
             : QObject::tr(" of %1", "RenderListener").arg(toQString(path)));
    // setMinimumDuration (0);
    m_totalFrames = steps;
    show();
  }

  // On the render's threads, also for a frame that failed; false: stop
  bool onFrameCompleted() {
    bool ret = wasCanceled();
    if (m_frameCounter + 1 < m_totalFrames)
      Message(this, ret ? -1 : ++m_frameCounter, m_progressBarString).send();
    else
      Message(this, -2, "").send();
    return !ret;
  }
  // output: the path asked for
  void onSequenceCompleted(const nt::EndReport &report,
                           const TFilePath &output) {
    Message(this, -1, "").send();
    if (!report.canceled)
      OnRenderCompleted(TFilePath(::to_wstring(std::string(report.file))),
                        report.failed > 0, true)
          .send();
    else if (report.failed > 0)
      // Frames that could not be written before the cancel. (Those left out
      // by it are not errors, and there is no level to view: known issue 108.)
      OnRenderCompleted(output, true, false).send();
  }

  // A frame failed to compute (an fx threw): the dialog goes, and the error
  // is said as for a frame that could not be written (known issue 107: the
  // dialog stayed, with no message, until Cancel was pressed).
  void onSequenceFailed(const nt::EndReport &report, const TFilePath &output) {
    Message(this, -1, "").send();
    OnRenderCompleted(*report.file
                          ? TFilePath(::to_wstring(std::string(report.file)))
                          : output,
                      true, false)
        .send();
  }

  void onCancel() override {
    m_isCanceled = true;  // the next frame that ends stops the render
    setLabelText(QObject::tr("Aborting render...", "RenderListener"));
    reset();
    hide();
  }
};

//---------------------------------------------------------

// A raster render: goes on after rasterRender() has returned, and deletes
// itself when the render has ended.
class RasterRender {
  EngineRender m_render;
  TFilePath m_fp;
  int m_dialogFrames;
  RenderListener *m_listener            = nullptr;
  QProgressBar *m_buildSceneProgressBar = nullptr;
  bool m_startReturned = false, m_ended = false;  // the main thread's

public:
  RasterRender(ToonzScene *scene, const TFilePath &fp, int dialogFrames)
      : m_render(scene, fp), m_fp(fp), m_dialogFrames(dialogFrames) {
    nt::RenderJob &job = *m_render.m_job;
    // Precomputing causes a long delay for ffmpeg imported types
    job.setPrecompute(Preferences::instance()->getPrecompute());
    job.setPrepareCallback(&RasterRender::onPrepare, this);
    job.setFrameCallback(&RasterRender::onFrame, this,
                         nt::CallbackThread::render);
    job.setEndCallback(&RasterRender::onEnd, this);
  }

  static void start(std::unique_ptr<RasterRender> render) {
    if (!render->m_render.start()) return;
    render->m_startReturned = true;
    if (!render->m_ended) render.release();
  }

private:
  static void onPrepare(void *context, const nt::PrepareReport &report) {
    static_cast<RasterRender *>(context)->prepare(report);
  }
  static void onFrame(void *context, const nt::FrameReport &) {
    RasterRender *render = static_cast<RasterRender *>(context);
    if (!render->m_listener->onFrameCompleted())
      render->m_render.m_job->cancel();
  }
  static void onEnd(void *context, const nt::EndReport &report) {
    RasterRender *render = static_cast<RasterRender *>(context);
    if (report.done)
      render->m_listener->onSequenceCompleted(report, render->m_fp);
    else if (!report.canceled)
      render->m_listener->onSequenceFailed(report, render->m_fp);
    // the job is not deleted inside its own call
    TThread::mainThreadDispatcher()->post([render] {
      render->m_ended = true;
      if (render->m_startReturned) delete render;
    });
  }

  void prepare(const nt::PrepareReport &report) {
    if (report.prepared == 0) {
      /*-- Create progress dialog --*/
      m_listener = new RenderListener(m_fp, m_dialogFrames, false);

      /*-- Progress bar showing buildSceneFx progress --*/
      m_buildSceneProgressBar =
          new QProgressBar(TApp::instance()->getMainWindow());
      m_buildSceneProgressBar->setAttribute(Qt::WA_DeleteOnClose);
      m_buildSceneProgressBar->setWindowFlags(Qt::SubWindow | Qt::Dialog);
      m_buildSceneProgressBar->setMinimum(0);
      m_buildSceneProgressBar->setMaximum(report.frames - 1);
      m_buildSceneProgressBar->setValue(0);
      m_buildSceneProgressBar->move(600, 500);
      m_buildSceneProgressBar->setWindowTitle(
          QObject::tr("Building Schematic...", "RenderCommand"));
      m_buildSceneProgressBar->show();
    }
    if (report.prepared < report.frames)
      m_buildSceneProgressBar->setValue(report.prepared);
    else /*-- Close progress bar --*/
      m_buildSceneProgressBar->close();
  }
};

//---------------------------------------------------------

void RenderCommand::rasterRender(bool isPreview) {
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();

  if (isPreview) {
    // Let the PreviewFxManager own the rest. Just pass him the current output
    // node.
    PreviewFxManager::instance()->showNewPreview(
        (TFx *)scene->getXsheet()->getFxDag()->getCurrentOutputFx());
    return;
  }

  const int numFrames = (int)m_frames.m_frames.size();
  RasterRender::start(std::unique_ptr<RasterRender>(
      new RasterRender(scene, m_fp, ((numFrames - 1) / m_step) + 1)));
}

//===================================================================

class MultimediaProgressBar final : public DVGui::ProgressDialog {
  QString m_progressBarString;
  int m_frameCounter;
  int m_columnCounter;
  int m_pbCounter;
  int m_mode;
  nt::RenderJob *m_job;  // null once the render has ended

  //----------------------------------------------------------

  class Message final : public TThread::Message {
    MultimediaProgressBar *m_pb;
    int m_frame;
    int m_column;
    int m_pbValue;
    QString m_labelText;

  public:
    Message(MultimediaProgressBar *pb, int frame, int column, int pbValue,
            const QString &labelText)
        : TThread::Message()
        , m_pb(pb)
        , m_frame(frame)
        , m_column(column)
        , m_pbValue(pbValue)
        , m_labelText(labelText) {}

    TThread::Message *clone() const override { return new Message(*this); }

    void onDeliver() override {
      if (m_pbValue == -1)
        m_pb->hide();
      else {
        QString modeStr(
            m_pb->m_mode == MultimediaRenderer::COLUMNS
                ? QObject::tr("column ",
                              "MultimediaProgressBar label (mode name)")
                : QObject::tr("layer ",
                              "MultimediaProgressBar label (mode name)"));
        m_pb->setLabelText(QObject::tr("Rendering %1%2, frame %3 / %4",
                                       "MultimediaProgressBar label")
                               .arg(modeStr)
                               .arg(m_column)
                               .arg(m_frame)
                               .arg(m_labelText));
        m_pb->setValue(m_pbValue);
      }
    }
  };

  //----------------------------------------------------------

public:
  MultimediaProgressBar(nt::RenderJob *job, const TFilePath &path, int frames,
                        int columns)
      : ProgressDialog(
            QObject::tr("Rendering %1 frames of %2", "MultimediaProgressBar")
                .arg(frames)
                .arg(toQString(path)),
            QObject::tr("Cancel"), 0, frames * columns)
      , m_mode(job->multimedia())
      , m_job(job)
      , m_frameCounter(0)
      , m_columnCounter(0)
      , m_pbCounter(0) {
#ifdef MACOSX
    // Modal dialogs seem to be preventing the execution of
    // Qt::BlockingQueuedConnections on MAC...!
    setModal(false);
#else
    setWindowModality(Qt::ApplicationModal);
#endif
    setWindowFlags(Qt::WindowTitleHint | Qt::CustomizeWindowHint);
    m_progressBarString =
        QObject::tr("%1 of %2",
                    "MultimediaProgressBar - [totalframe] of [path]")
            .arg(frames)
            .arg(toQString(path));
    show();
  }

  // On the render's threads
  void onFrameCompleted() {
    bool ret = wasCanceled();
    Message(this, ++m_frameCounter, m_columnCounter, ret ? -1 : ++m_pbCounter,
            m_progressBarString)
        .send();
  }

  void onSequenceCompleted() {
    m_frameCounter = 0;
    Message(this, m_frameCounter, ++m_columnCounter, m_pbCounter,
            m_progressBarString)
        .send();
    // OnRenderCompleted(fp).send();   //No output should have been put in cache
    // - and no viewfile to be called...
  }

  void onRenderCompleted() {
    Message(this, -1, -1, -1, "").send();
    // OnRenderCompleted(fp).send();
  }

  // Hidden when the frames being computed have ended: then the render's
  // start() returns, and rendered() is called.
  void onCancel() override {
    m_isCanceled = true;
    setLabelText(QObject::tr("Aborting render...", "MultimediaProgressBar"));
    if (m_job) m_job->cancel();
  }
  void rendered() {
    m_job = nullptr;
    if (!wasCanceled()) return;
    reset();
    hide();
  }
};

//---------------------------------------------------------

//! Specialized render invocation for multimedia rendering.
void RenderCommand::multimediaRender() {
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();

  struct Context {
    EngineRender m_render;
    TFilePath m_fp;
    MultimediaProgressBar *m_listener = nullptr;
    ~Context() {
      if (m_listener) m_listener->rendered();
    }
  } context{{scene, m_fp}, m_fp};

  nt::RenderJob &job = *context.m_render.m_job;
  job.setPrepareCallback(
      [](void *c, const nt::PrepareReport &report) {
        Context &context   = *static_cast<Context *>(c);
        context.m_listener = new MultimediaProgressBar(
            context.m_render.m_job.get(), context.m_fp, report.frames,
            report.columns);
      },
      &context);
  job.setFrameCallback(
      [](void *c, const nt::FrameReport &) {
        static_cast<Context *>(c)->m_listener->onFrameCompleted();
      },
      &context, nt::CallbackThread::render);
  job.setEndCallback(
      [](void *c, const nt::EndReport &report) {
        MultimediaProgressBar *listener = static_cast<Context *>(c)->m_listener;
        if (report.column >= 0)
          listener->onSequenceCompleted();
        else if (!listener->wasCanceled())
          listener->onRenderCompleted();
      },
      &context);

  context.m_render.start();  // returns when the render has ended
}

//===================================================================

void RenderCommand::onRender() { doRender(false); }

void RenderCommand::onFastRender() {
  TOutputProperties *prop = TApp::instance()
                                ->getCurrentScene()
                                ->getScene()
                                ->getProperties()
                                ->getOutputProperties();
  QString sceneName = QString::fromStdWString(
      TApp::instance()->getCurrentScene()->getScene()->getSceneName());
  QString location = Preferences::instance()->getFastRenderPath();
  if (location == "desktop" || location == "Desktop") {
    location =
        QStandardPaths::writableLocation(QStandardPaths::DesktopLocation);
  }
  TFilePath path     = TFilePath(location) + TFilePath(sceneName + ".mp4");
  TFilePath currPath = prop->getPath();

  QStringList formats;
  TImageWriter::getSupportedFormats(formats, true);
  TLevelWriter::getSupportedFormats(formats, true);
  Tiio::Writer::getSupportedFormats(formats, true);
  if (!formats.contains("mp4")) {
    QString msg = QObject::tr(
        "FFmpeg not found, please set the location in the Preferences and "
        "restart.");
    DVGui::warning(msg);
    return;
  }
  prop->setPath(path);
  doRender(false);
  prop->setPath(currPath);
}

void RenderCommand::onPreview() { doRender(true); }

//---------------------------------------------------------

void RenderCommand::doRender(bool isPreview) {
  bool isWritable = true;
  bool isMultiFrame;
  /*-- Initialization. Calculate frame range and, for Render, also create output
   * path from OutputSettings --*/
  if (!init(isPreview)) return;
  if (m_fp.getDots() == ".") {
    isMultiFrame = false;
    TFileStatus fs(m_fp);
    if (fs.doesExist()) isWritable = fs.isWritable();
  } else {
    isMultiFrame  = true;
    TFilePath dir = m_fp.getParentDir();
    QDir qDir(QString::fromStdWString(dir.getWideString()));
    QString levelName = QString::fromStdWString(m_fp.getWideName());
    QString levelType = QString::fromStdString(m_fp.getType());

    // Replace QRegExp with QRegularExpression
    QString exp = QRegularExpression::escape(levelName) + "\\.[0-9]{1,4}\\." +
                  QRegularExpression::escape(levelType);
    QRegularExpression regExp(exp);

    QStringList list = qDir.entryList(QDir::Files);
    QStringList livelFrames;

    // Filter with QRegularExpression
    for (const QString &file : list) {
      if (regExp.match(file).hasMatch()) {
        livelFrames.append(file);
      }
    }

    int i;
    for (i = 0; i < livelFrames.size() && isWritable; i++) {
      TFilePath frame = dir + TFilePath(livelFrames[i].toStdWString());
      if (frame.isEmpty() || !frame.isAbsolute()) continue;
      TFileStatus fs(frame);
      isWritable = fs.isWritable();
    }
  }
  if (!isWritable) {
    QString str = QObject::tr(
        "It is not possible to write the output:  the file", "RenderCommand");
    str += isMultiFrame ? QObject::tr("s are read only.", "RenderCommand")
                        : QObject::tr(" is read only.", "RenderCommand");
    DVGui::warning(str);
    return;
  }

  ToonzScene *scene = 0;
  TCamera *camera   = 0;

  try {
    /*-- Mode that calculates for each line connected to the Xsheet node.
            When MultipleRender and Schematic Flows or Fx Schematic Terminal
    Nodes are selected
    --*/
    if (m_multimediaRender)
      multimediaRender();

    else
      /*-- Normal rendering --*/
      rasterRender(isPreview);
  } catch (TException &e) {
    DVGui::warning(QString::fromStdString(::to_string(e.getMessage())));
  } catch (...) {
    DVGui::warning(
        QObject::tr("It is not possible to complete the rendering."));
  }
}

//===================================================================
