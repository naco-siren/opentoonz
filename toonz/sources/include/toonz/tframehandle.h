#pragma once

#ifndef TFRAMEHANDLE_H
#define TFRAMEHANDLE_H

#include "toonz/tframehandlecore.h"

#include <QObject>
#include <QString>

class QWidget;

#undef DVAPI
#undef DVVAR
#ifdef TOONZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

// The current frame for the interface (step 16c of doc/nexttoonz_core_noqt.md,
// decision Q16-A (b)): TFrameHandleCore (toonz/tframehandlecore.h, toonzlib, no Qt) with
// the Qt signals TFrameHandle always had, emitted by a listener this object adds
// to itself first, so at the same moments and in the same order as
// before. Every handle the program makes is one of these (the core takes
// and gives TFrameHandleCore; qtHandle() turns one back, toonzqt/qthandle.h).
//
// It is also the core's clock: a QObject timer.
class DVAPI TFrameHandle final : public QObject, public TFrameHandleCore {
  Q_OBJECT

  int m_timerId;

public:
  TFrameHandle();
  ~TFrameHandle();

  QString getFrameIndexName(int index) const;
  void setFrameIndexByName(const QString &str);

  void emitTriggerNextKeyframe(QWidget *panel) {
    emit triggerNextKeyframe(panel);
  }
  void emitTriggerPrevKeyframe(QWidget *panel) {
    emit triggerPrevKeyframe(panel);
  }

public slots:
  void nextFrame(TFrameId id = 0) { TFrameHandleCore::nextFrame(id); }
  void prevFrame() { TFrameHandleCore::prevFrame(); }
  void firstFrame() { TFrameHandleCore::firstFrame(); }
  void lastFrame() { TFrameHandleCore::lastFrame(); }
  void setPlaying(bool isPlaying) { TFrameHandleCore::setPlaying(isPlaying); }

signals:
  void frameSwitched();
  void scrubStarted();
  void scrubStopped();
  void frameTypeChanged();
  void isPlayingStatusChanged();
  // the interface's alone
  void triggerNextKeyframe(QWidget *panel);
  void triggerPrevKeyframe(QWidget *panel);

protected:
  void startClock(int intervalMs) override;
  void stopClock() override;
  void timerEvent(QTimerEvent *event) override;
};

#endif
