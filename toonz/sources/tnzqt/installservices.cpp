// TnzQt::installServices() (tnzqt.h, step 20e of doc/nexttoonz_core_noqt.md):
// the one place that says which Qt is behind which service of the core.

#include "tnzqt.h"
#include "qtservices.h"

#include "../../../core/tnzcore/tcontenthistorydate.h"
#include "tconvert.h"
#include "tenv.h"
#include "tfilepath.h"
#include "tglentries.h"
#include "tkeyvaluestore.h"
#include "tnotanimatableparam.h"
#include "toonz/preferences.h"
#include "tsound.h"
#include "tsystem.h"
#include "ttextoutlines.h"
#include "ttextservice.h"
#include "tthread.h"
#include "ttranslatabletext.h"

#include <QCoreApplication>
#include <QString>

#include <atomic>
#include <cassert>
#include <cstdio>

namespace {

const TShiftJisCodec shiftJisOfQt = {&fromShiftJisWithQt, &toShiftJisWithQt};

// A program that draws with OpenGL forgot TGLView::install(): say so, once.
void tellMissingGl(const char *what) {
  static std::atomic<bool> told{false};
  if (!told.exchange(true))
    std::fprintf(stderr,
                 "NextToonz: %s needs the OpenGL view (TGLView::install()), "
                 "which this program has not installed; nothing is drawn\n",
                 what);
  assert(!"an OpenGL seam is not installed");
}

}  // namespace

void TnzQt::installServices() {
  TKeyValueStore::setFactory(&openQSettingsStore);
  setDataTranslator(&translateWithQt);
  setInterfaceTranslator(&translateWithQt);
  TThread::setDispatcherInstaller(&initThreadQt);
  TContentHistoryDate::setFormatter(&formatHistoryDateWithQt);
  setShiftJisCodec(&shiftJisOfQt);
#ifndef __APPLE__
  TFrameId::setLetterOrder(&compareLettersWithQt);
#endif
  TSystem::setShowDocumentService(&showDocumentWithQt);
  TSystem::setStandardLocationsService(&standardLocationsWithQt);
#ifdef LINUX
  TSystem::setRecycleBinService(&moveFileToRecycleBinWithQt);
#endif
  TTextService::setService(textServiceWithQt());
  TTextOutlines::setService(textOutlinesWithQt());
  TFontParam::setDefaultFontProvider(&defaultFontWithQt);
  Preferences::setLevelFormatMatcher(&levelFormatMatchesWithQt);
  TSoundOutputDevice::setDeviceFormatService(&nearestQtDeviceFormat);
  TSoundOutputDevice::setScrubPlayerService(&newQtScrubPlayer);
  TGLEntries::setMissingHandler(&tellMissingGl);
}

void TnzQt::nameApplication() {
  QCoreApplication::setOrganizationName(
      QString::fromStdString(TEnv::getApplicationName()));
  QCoreApplication::setOrganizationDomain("");
  QCoreApplication::setApplicationName(
      QString::fromStdString(TEnv::getApplicationName()));
}

#ifndef MACOSX
// The macOS implementations are in windowrestoration_mac.mm.
void TnzQt::disableWindowStateRestoration() {}
void TnzQt::stayOutOfTheDock() {}
#endif
