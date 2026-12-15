// The renderer of an Fx Settings page's histograms (toonzqt/
// fxhistogramrender.h). Known issue 121: each page made one, with a whole
// TRenderer, and never freed it; it could not simply be deleted, as a
// render of it may still be running and call its port. close() deletes it
// at once when idle, or aborts the render and deletes it once it is over.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tfx.h"
#include "toonz/toonzscene.h"
#include "toonzqt/fxhistogramrender.h"
#include "toonzqt/histogram.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEvent>
#include <QPointer>

namespace {

// The events are processed, deferred deletions included, until the object
// is gone, for at most ten seconds
bool deletedSoon(const QPointer<FxHistogramRender> &p) {
  QElapsedTimer timer;
  timer.start();
  while (!p.isNull() && timer.elapsed() < 10000) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  }
  return p.isNull();
}

}  // namespace

TEST(FxHistogramRender, ClosedIdleItIsDeletedAtOnce) {
  QPointer<FxHistogramRender> render = new FxHistogramRender();
  render->close();
  EXPECT_TRUE(render.isNull());
}

TEST(FxHistogramRender, ClosedWhileRenderingItIsDeletedWhenTheRenderEnds) {
  ToonzScene scene;
  Histograms histograms;
  TFxP fx = TFx::create("STD_colorCardFx");
  ASSERT_TRUE(fx);
  QPointer<FxHistogramRender> render = new FxHistogramRender();
  render->setScene(&scene);
  render->setHistograms(&histograms);
  render->computeHistogram(fx, 0);
  // a render was started: the port must outlive it
  render->close();
  ASSERT_FALSE(render.isNull());
  EXPECT_TRUE(deletedSoon(render));
}
