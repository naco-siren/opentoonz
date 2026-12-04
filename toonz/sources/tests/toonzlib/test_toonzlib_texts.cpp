// toonzlib's texts for the interface and the translated names it stores in
// scenes and palettes (step 17a of doc/nexttoonz_core_noqt.md, for Q17-C):
// pinned before tr() gives way to the core's translation entry, so that
// the context each text is translated in, and what %1, %2 ... become, stay
// the same.
//
// A translator that marks every lookup is installed: a text comes out as
// [context|source] (and [context|source|disambiguation]) with the
// arguments substituted afterwards, the way QString::arg does on the
// translation. So the pinned files show the context, the source text and
// the arguments of each, as English (no translator) shows the final text.
// The texts are compared with data/texts/*.txt.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tdoubleparam.h"
#include "tfx.h"
#include "tpalette.h"
#include "tundo.h"
#include "orientation.h"
#include "toonz/customvectorbrushexporter.h"
#include "toonz/doubleparamcmd.h"
#include "toonz/fxcommand.h"
#include "toonz/fxdag.h"
#include "toonz/tcolumnfxset.h"
#include "toonz/mypaintbrushstyle.h"
#include "toonz/palettecmd.h"
#include "toonz/sceneproperties.h"
#include "toonz/stageobjectutil.h"
#include "toonz/tcolumnfx.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tpalettehandlecore.h"
#include "toonz/tstageobjectcmd.h"
#include "toonz/tstageobjectid.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshsimplelevel.h"
#include "tconvert.h"
#include "tmessage.h"

#include <QCoreApplication>
#include <QString>
#include <QTranslator>

#include <memory>
#include <vector>
#include <string>

using nexttoonz_test::expectPinnedText;

namespace {

class MarkingTranslator final : public QTranslator {
public:
  bool isEmpty() const override { return false; }
  QString translate(const char *context, const char *sourceText,
                    const char *disambiguation = nullptr,
                    int = -1) const override {
    QString s = "[" + QString::fromUtf8(context) + "|" +
                QString::fromUtf8(sourceText);
    if (disambiguation && *disambiguation)
      s += "|" + QString::fromUtf8(disambiguation);
    return s + "]";
  }
};

// Runs the cases twice, as English and marked, into one text.
class Texts {
  std::string m_text;

public:
  void add(const std::string &label, const std::wstring &text) {
    m_text += label + ": " + QString::fromStdWString(text).toStdString() + "\n";
  }
  void add(const std::string &label, const QString &text) {
    m_text += label + ": " + text.toStdString() + "\n";
  }
  void section(const std::string &title) { m_text += "# " + title + "\n"; }
  const std::string &text() const { return m_text; }
};

std::wstring lastHistory() {
  TUndoManager *m = TUndoManager::manager();
  TUndo *u        = m->getUndoItem(m->getHistoryCount());
  return u ? u->getHistoryString() : L"-";
}

// The undos of the commands, each with its arguments.
void historyTexts(Texts &t) {
  TUndoManager::manager()->reset();
  std::unique_ptr<ToonzScene> scene(new ToonzScene());
  TXsheetHandleCore xsh;
  xsh.setXsheet(scene->getXsheet());
  TObjectHandleCore obj;
  TFrameHandleCore frame;

  // palettes
  TPaletteHandleCore ph;
  TPaletteP p = new TPalette();
  p->setPaletteName(L"Pal");
  ph.setPalette(p.getPointer(), 1);
  PaletteCmd::addPage(&ph, L"page");
  t.add("palette.addPage", lastHistory());
  PaletteCmd::createStyle(&ph, p->getPage(0));
  t.add("palette.createStyle", lastHistory());
  PaletteCmd::renamePalettePage(&ph, 1, L"renamed");
  t.add("palette.renamePage", lastHistory());
  ph.setStyleIndex(1);
  PaletteCmd::renamePaletteStyle(&ph, L"style");
  t.add("palette.renameStyle", lastHistory());
  PaletteCmd::destroyPage(&ph, 1);
  t.add("palette.destroyPage", lastHistory());
  ph.toggleAutopaint();
  t.add("palettehandle.toggleAutopaint", lastHistory());

  // stage objects
  TStageObjectCmd::addNewCamera(&xsh, &obj);
  t.add("stageobject.addNewCamera", lastHistory());
  TStageObjectCmd::addNewPegbar(&xsh, &obj);
  t.add("stageobject.addNewPegbar", lastHistory());
  TStageObjectCmd::rename(TStageObjectId::PegbarId(0), "peg", &xsh);
  t.add("stageobject.rename", lastHistory());
  for (TStageObject::Channel c :
       {TStageObject::T_X, TStageObject::T_Angle, TStageObject::T_ScaleX}) {
    TStageObjectValues v(TStageObjectId::PegbarId(0), c);
    v.setXsheetHandle(&xsh);
    v.setFrameHandle(&frame);
    t.add("stageobject.values " + std::to_string(int(c)),
          v.getStringForHistory());
  }
  {
    TStageObjectValues v(TStageObjectId::PegbarId(0), TStageObject::T_X,
                         TStageObject::T_Y);
    v.setXsheetHandle(&xsh);
    v.setFrameHandle(&frame);
    t.add("stageobject.values two channels", v.getStringForHistory());
  }

  // keyframes
  TDoubleParamP param = new TDoubleParam(1.0);
  param->setName("param");
  KeyframeSetter::setValue(param.getPointer(), 3, 2.0);
  t.add("keyframe.setValue", lastHistory());
  KeyframeSetter::removeKeyframeAt(param.getPointer(), 3);
  t.add("keyframe.remove", lastHistory());

  // fx
  TFxP blur = TFx::create("STD_blurFx");
  TFxP glow = TFx::create("STD_glowFx");
  if (blur && glow) {
    FxDag *dag = scene->getXsheet()->getFxDag();
    dag->getInternalFxs()->addFx(blur.getPointer());
    dag->assignUniqueId(blur.getPointer());
    dag->getInternalFxs()->addFx(glow.getPointer());
    dag->assignUniqueId(glow.getPointer());
    TFxCommand::renameFx(blur.getPointer(), L"blurred", &xsh);
    t.add("fx.rename", lastHistory());
    TFxCommand::connectNodesToXsheet({blur}, &xsh);
    t.add("fx.connectToXsheet", lastHistory());
    TFxCommand::disconnectNodesFromXsheet({blur}, &xsh);
    t.add("fx.disconnectFromXsheet", lastHistory());
    TFxCommand::groupFxs({blur, glow}, &xsh);
    t.add("fx.group", lastHistory());
    TFxCommand::renameGroup({blur, glow}, L"group", false, &xsh);
    t.add("fx.renameGroup", lastHistory());
    TFxCommand::createOutputFx(&xsh, blur.getPointer());
    t.add("fx.createOutput", lastHistory());
  } else
    t.add("fx", QString("(no standard fx)"));
  TUndoManager::manager()->reset();
}

// Names the core stores in data: the default cell marks and colour
// filters of a scene, the orientations' captions.
void dataTexts(Texts &t) {
  TSceneProperties props;
  for (const auto &m : props.getCellMarks()) t.add("cellMark", m.name);
  for (const auto &f : props.getColorFilters()) t.add("colorFilter", f.name);
  for (const Orientation *o : Orientations::all())
    t.add("orientation " + o->name().toStdString(), o->caption());
}

// Error messages of the exporters.
void messageTexts(Texts &t) {
  std::wstring message;  // a QString until step 17e
  CustomVectorBrushExporter::PreparedFile prepared;
  CustomVectorBrushExporter::Source source;
  CustomVectorBrushExporter::prepare(
      source, nexttoonz_test::makeScratchDir("texts_brush"), prepared, message);
  t.add("vectorbrush.prepare (no frames)", message);

  QString error;
  TMyPaintBrushStyle style(TFilePath("missing_brush.myb"));
  style.saveBrushAs(nexttoonz_test::makeScratchDir("texts_mypaint") +
                        "copy.myb",
                    error);
  t.add("mypaint.saveBrushAs (missing source)", error);

  // a level's load warnings and the titles of their message boxes (17h).
  // Not by loading a cut pli: pli_io.cpp asserts that every frame was found
  // just before it reports the partial load, so a debug build stops there;
  // the warning itself is in the manual checks (8.6, 23).
  const TFilePath path(L"+drawings/\u65e5\u672c level.pli");
  for (const TMessage &m : {TXshSimpleLevel::partialLoadWarning(path),
                            TXshSimpleLevel::tooManySamplesWarning(path)}) {
    t.add("load warning title", QString::fromStdString(m.title));
    // as the interface builds it (corefeedback.cpp)
    QString text = m.text.translate
                       ? QCoreApplication::translate(m.text.context.c_str(),
                                                     m.text.source.c_str())
                       : QString::fromStdString(m.text.source);
    for (const TTranslatableText &a : m.args)
      text = text.arg(QString::fromStdString(a.source));
    t.add("load warning", text);
  }
}

std::string allTexts() {
  Texts t;
  t.section("history");
  historyTexts(t);
  t.section("data");
  dataTexts(t);
  t.section("messages");
  messageTexts(t);
  return t.text();
}

}  // namespace

TEST(ToonzlibTexts, AsEnglish) {
  expectPinnedText("texts", "english", allTexts());
}

TEST(ToonzlibTexts, TheirContextsAndArguments) {
  MarkingTranslator marking;
  QCoreApplication::installTranslator(&marking);
  const std::string text = allTexts();
  QCoreApplication::removeTranslator(&marking);
  expectPinnedText("texts", "marked", text);
}

