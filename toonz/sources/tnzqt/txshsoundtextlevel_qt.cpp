// The QString members of TXshSoundTextLevel and TXshSoundTextColumn, for the
// interface (step 17e of doc/nexttoonz_core_noqt.md): built with Qt only.

#include "toonz/txshsoundtextcolumn.h"
#include "toonz/txshsoundtextlevel.h"

#include <QList>
#include <QString>

void TXshSoundTextLevel::setFrameText(int frameIndex, QString text) {
  setFrameTextW(frameIndex, text.toStdWString());
}

QString TXshSoundTextLevel::getFrameText(int frameIndex) const {
  if (frameIndex >= (int)m_framesText.size()) return QString();
  return QString::fromStdWString(getFrameTextW(frameIndex));
}

void TXshSoundTextColumn::createSoundTextLevel(int row,
                                               QList<QString> textList) {
  std::vector<std::wstring> texts;
  for (const QString &t : textList) texts.push_back(t.toStdWString());
  createSoundTextLevel(row, texts);
}
