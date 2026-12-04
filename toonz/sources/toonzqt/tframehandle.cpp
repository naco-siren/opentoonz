#include "toonz/tframehandle.h"

TFrameHandle::TFrameHandle() : m_timerId(0) {
  addListener([this](Event event) {
    switch (event) {
    case Event::FrameSwitched:
      emit frameSwitched();
      break;
    case Event::ScrubStarted:
      emit scrubStarted();
      break;
    case Event::ScrubStopped:
      emit scrubStopped();
      break;
    case Event::FrameTypeChanged:
      emit frameTypeChanged();
      break;
    case Event::IsPlayingStatusChanged:
      emit isPlayingStatusChanged();
      break;
    }
  });
}

TFrameHandle::~TFrameHandle() {}

void TFrameHandle::startClock(int intervalMs) {
  if (m_timerId != 0) killTimer(m_timerId);
  m_timerId = startTimer(intervalMs);
}

void TFrameHandle::stopClock() {
  if (m_timerId != 0) killTimer(m_timerId);
  m_timerId = 0;
}

void TFrameHandle::timerEvent(QTimerEvent *) { tick(); }

QString TFrameHandle::getFrameIndexName(int index) const {
  if (getFrameType() == LevelFrame) {
    if (getFid().getNumber() <= 0)
      return "";
    else {
      return QString::number(getFid().getNumber());
    }
  } else
    return QString::number(getFrame() + 1);
}

void TFrameHandle::setFrameIndexByName(const QString &str) {
  int num = str.toInt();
  if (getFrameType() == LevelFrame) {
    setFid(TFrameId(num));
  } else
    setFrame(num - 1);
}
