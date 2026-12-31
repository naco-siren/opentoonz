#include "shell/shellscenesettings.h"

#include "shell/shellapplication.h"

#include "toonz/sceneproperties.h"
#include "toonz/tcamera.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tsheetcmd.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "tools/toolhandlecore.h"
#include "toutputproperties.h"
#include "tundo.h"

#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace {

// Without the spaces around it, and nothing else behind it
template <class T>
bool readNumber(std::string text, T &value) {
  for (char &c : text)
    if (c == ',') c = '.';
  std::istringstream in(text);
  in.imbue(std::locale::classic());
  return (in >> value) && (in >> std::ws).eof();
}

}  // namespace

const std::vector<ShellSceneSettings::Preset> &ShellSceneSettings::presets() {
  static const std::vector<Preset> all = {
      {"HD", TDimension(1920, 1080)},
      {"4K UHD", TDimension(3840, 2160)},
      {"Vertical HD", TDimension(1080, 1920)},
      {"Square", TDimension(1080, 1080)}};
  return all;
}

const std::vector<double> &ShellSceneSettings::rates() {
  static const std::vector<double> all = {12, 23.976, 24, 25, 29.97, 30, 60};
  return all;
}

bool ShellSceneSettings::readSide(const std::string &text, int &side) {
  int value;
  if (!readNumber(text, value) || value < 1 || value > MaxSide) return false;
  side = value;
  return true;
}

// (the limits of TSheetCmd::setFrameRate())
bool ShellSceneSettings::readRate(const std::string &text, double &rate) {
  double value;
  if (!readNumber(text, value) || !(value >= 1 && value <= 100)) return false;
  rate = value;
  return true;
}

std::string ShellSceneSettings::rateText(double rate) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out.precision(6);
  out << std::round(rate * 1000) / 1000;
  return out.str();
}

ShellSceneSettings::ShellSceneSettings(ShellApplication &app) : m_app(app) {}

TDimension ShellSceneSettings::size() const {
  return m_app.getCurrentXsheet()
      ->getXsheet()
      ->getStageObjectTree()
      ->getCurrentCamera()
      ->getRes();
}

double ShellSceneSettings::rate() const {
  return m_app.getCurrentScene()
      ->getScene()
      ->getProperties()
      ->getOutputProperties()
      ->getFrameRate();
}

TCmdResult ShellSceneSettings::set(const TDimension &size, double rate) {
  if (m_app.getCurrentTool()->isToolBusy()) return TCmdResult::nothing();
  const TXsheetCmdContext &ctx = m_app.getXsheetCmdContext();
  // what the form shows of a rate with more decimals is not another one
  const bool isRateNew = rateText(rate) != rateText(this->rate());
  const bool isSizeNew = size != this->size();
  if (!isRateNew && !isSizeNew) return TCmdResult::nothing();
  TUndoManager::manager()->beginBlock();
  bool isDone = isSizeNew && TSheetCmd::setCameraRes(size, ctx);
  if (isRateNew) isDone = TSheetCmd::setFrameRate(rate, ctx) || isDone;
  TUndoManager::manager()->endBlock();
  return isDone ? TCmdResult::ok() : TCmdResult::nothing();
}
