// Loaded into a sandboxed OpenToonz by drive.py (DYLD_INSERT_LIBRARIES): runs
// the editing steps of a script through the application's own commands,
// selections, drag tools and popups, and writes down what each step changed.
// A development tool: not part of the application, not built by CMake.
// What the steps are: tools/appdrive/README.md.
#include "levelcreatepopup_private.h"  // (made by drive.py) first: see there
#include "seen.h"

#include "cellkeyframeselection.h"
#include "cellposition.h"
#include "cellselection.h"
#include "columnselection.h"
#include "expressionreferencemanager.h"
#include "toonz/tstageobjectcmd.h"
#include "filmstripselection.h"
#include "iocommand.h"
#include "keyframeselection.h"
#include "subscenecommand.h"
#include "levelcommand.h"
#include "menubarcommandids.h"
#include "sceneviewer.h"
#include "tapp.h"
#include "tproperty.h"
#include "tools/tool.h"
#include "tools/toolhandle.h"
#include "toonz/tdrawingcmd.h"
#include "toonz/childstack.h"
#include "toonz/fxdag.h"
#include "toonz/levelset.h"
#include "toonz/preferences.h"
#include "toonz/sceneproperties.h"
#include "toonz/tcolumnhandle.h"
#include "toonz/tframehandle.h"
#include "toonz/tobjecthandle.h"
#include "toonz/toonzfolders.h"
#include "toonz/onionskinmask.h"
#include "toonz/toonzscene.h"
#include "toonz/tonionskinmaskhandle.h"
#include "toutputproperties.h"
#include "toonz/tscenehandle.h"
#include "toonz/tstageobject.h"
#include "toonz/txsheet.h"
#include "toonz/txsheethandle.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshlevelhandle.h"
#include "toonz/txshsimplelevel.h"
#include "toonzqt/clipboarddata.h"
#include "toonzqt/doublefield.h"
#include "toonzqt/intfield.h"
#include "toonzqt/lineedit.h"
#include "toonzqt/menubarcommand.h"
#include "toonzqt/tselectionhandle.h"
#include "tenv.h"
#include "timagecache.h"
#include "tmsgcore.h"
#include "trasterimage.h"
#include "tstream.h"
#include "tstroke.h"
#include "ttoonzimage.h"
#include "tdoubleparam.h"
#include "tundo.h"
#include "tvectorimage.h"
#include "xsheetdragtool.h"
#include "xsheetviewer.h"
#include "tests/unit/toonzlib/scene_canonical.h"
#include "palette.h"
#include "toonz/palettecmd.h"
#include "toonzqt/styleeditor.h"

#import <AppKit/AppKit.h>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCryptographicHash>
#include <QDialog>
#include <QElapsedTimer>
#include <QPointer>
#include <QScreen>
#include <QEventLoop>
#include <QFileDialog>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QOpenGLWidget>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QThread>
#include <QTimer>
#include <cstdio>
#include <cstdlib>
#include <cxxabi.h>
#include <fstream>
#include <set>
#include <unistd.h>

// The person at the machine keeps their clipboard: the application gets one
// of its own.
static OSStatus ownPasteboard(CFStringRef name, PasteboardRef *ref) {
  if (name && CFEqual(name, kPasteboardClipboard)) name = kPasteboardUniqueName;
  return PasteboardCreate(name, ref);
}
__attribute__((used, section("__DATA,__interpose"))) static struct {
  const void *with, *what;
} interposed[] = {{(const void *)ownPasteboard, (const void *)PasteboardCreate}};

namespace {
FILE *out;
void say(const QString &s) {
  fprintf(out, "%s\n", s.toUtf8().constData());
  fflush(out);
}
QString env(const char *n) {
  const char *v = getenv(n);
  return v ? QString::fromUtf8(v) : QString();
}
// of the strokes' points: 7 digits in the records; every bit for native.py
QString num(double v) {
  static const bool isExact = getenv("DRIVE_EXACT") != nullptr;
  quint64 bits;
  memcpy(&bits, &v, sizeof bits);
  return isExact ? QString::number(bits, 16) : QString::number(v, 'g', 7);
}
QString text(const std::wstring &s) { return QString::fromStdWString(s); }
TApp *app() { return TApp::instance(); }
ToonzScene *scene() { return app()->getCurrentScene()->getScene(); }
TXsheet *sheet() { return app()->getCurrentXsheet()->getXsheet(); }
XsheetViewer *viewer() { return app()->getCurrentXsheetViewer(); }

QString md5(const QByteArray &b) {
  return QCryptographicHash::hash(b, QCryptographicHash::Md5).toHex().left(8);
}
QString className(const std::type_info &t) {
  int s;
  char *n   = abi::__cxa_demangle(t.name(), 0, 0, &s);
  QString r = n;
  free(n);
  return r;
}

QString image(const TImageP &img) {
  if (!img) return "none";
  if (TVectorImageP v = img) {
    QByteArray b;
    for (UINT i = 0; i < v->getStrokeCount(); ++i) {
      TStroke *s = v->getStroke(i);
      b += QByteArray::number(s->getStyle()) + ":";
      for (int k = 0; k < s->getControlPointCount(); ++k) {
        const TThickPoint p = s->getControlPoint(k);
        b += (num(p.x) + "," + num(p.y) + "," + num(p.thick) + ";").toUtf8();
      }
    }
    return QString("v%1-%2").arg(v->getStrokeCount()).arg(md5(b));
  }
  TRasterP r;
  QString more;
  if (TToonzImageP t = img) {
    r            = t->getRaster();
    const TRect s = t->getSavebox();
    more = QString("[%1,%2,%3,%4]").arg(s.x0).arg(s.y0).arg(s.x1).arg(s.y1);
  } else if (TRasterImageP i = img)
    r = i->getRaster();
  if (!r) return "other";
  QByteArray b;
  r->lock();
  for (int y = 0; y < r->getLy(); ++y)
    b.append((const char *)r->getRawData(0, y), r->getLx() * r->getPixelSize());
  r->unlock();
  return QString("r%1x%2-%3").arg(r->getLx()).arg(r->getLy()).arg(md5(b)) + more;
}

QString cellName(const TXshCell &c) {
  if (c.isEmpty()) return "-";
  return text(c.m_level->getName()) + "." +
         QString::fromStdString(c.m_frameId.expand(TFrameId::NO_PAD));
}

typedef std::map<QString, QString> State;

void sheetState(State &s, const QString &where, TXsheet *x) {
  s[where] = QString("columns %1 frames %2")
                 .arg(x->getColumnCount()).arg(x->getFrameCount());
  for (int c = 0; c < x->getColumnCount(); ++c) {
    TXshColumn *col = x->getColumn(c);
    if (!col) continue;
    const TStageObjectId id = TStageObjectId::ColumnId(c);
    TStageObject *o         = x->getStageObject(id);
    QString l = QString("type %1").arg(int(col->getColumnType()));
    if (o)
      l += QString(" name %1%2 parent %3").arg(QString::fromStdString(o->getName()))
               .arg(o->hasSpecifiedName() ? "" : "*")
               .arg(QString::fromStdString(o->getParent().toString()));
    l += QString(" see%1%2 lock%3 op%4").arg(int(col->isCamstandVisible()))
             .arg(int(col->isPreviewVisible())).arg(int(col->isLocked())).arg(int(col->getOpacity()));
    if (TFx *fx = col->getFx())
      l += QString(" out%1").arg(fx->getOutputConnectionCount());
    l += " |";
    int r0, r1;
    if (TXshCellColumn *cc = col->getCellColumn()) {
      cc->getRange(r0, r1);
      for (int r = r0; r <= r1;) {
        const TXshCell cell = cc->getCell(r);
        int e               = r;
        while (e < r1 && cc->getCell(e + 1) == cell) ++e;
        l += QString(" %1%2:%3").arg(r).arg(e > r ? "-" + QString::number(e) : "").arg(cellName(cell));
        r = e + 1;
      }
    }
    s[where + QString(" col %1").arg(c, 2, 10, QChar('0'))] = l;
    TDoubleParam *y = o ? o->getParam(TStageObject::T_Y) : nullptr;
    if (y && y->getKeyframeCount() && y->getKeyframe(0).m_type == TDoubleKeyframe::Expression)
      s[where + QString(" col %1 expression").arg(c, 2, 10, QChar('0'))] =
          QString::fromStdString(y->getKeyframe(0).m_expressionText);
  }
}

void textWindowState(State &s);
State state() {
  State s;
  ToonzScene *sc = scene();
  sheetState(s, "top", sc->getTopXsheet());
  for (int i = 0; i < sc->getLevelSet()->getLevelCount(); ++i) {
    TXshLevel *l = sc->getLevelSet()->getLevel(i);
    QString d    = QString("type %1 path %2 dirty %3 |").arg(l->getType())
                    .arg(l->getPath().getQString()).arg(int(l->getSimpleLevel() && l->getSimpleLevel()->getDirtyFlag()));
    if (TXshSimpleLevel *sl = l->getSimpleLevel()) {
      std::vector<TFrameId> fids;
      sl->getFids(fids);
      for (auto &f : fids)
        d += " " + QString::fromStdString(f.expand(TFrameId::NO_PAD)) + "=" +
             image(sl->getFrame(f, false));
    } else if (TXshChildLevel *cl = l->getChildLevel()) {
      d = QString("child");
      sheetState(s, "sub " + text(l->getName()), cl->getXsheet());
    }
    s["level " + text(l->getName())] = d;
  }
  QString sel             = "none";
  TSelection *selection   = app()->getCurrentSelection()->getSelection();
  if (auto *ck = dynamic_cast<TCellKeyframeSelection *>(selection)) selection = ck->getCellSelection();
  if (auto *c = dynamic_cast<TCellSelection *>(selection)) {
    int r0, c0, r1, c1;
    c->getSelectedCells(r0, c0, r1, c1);
    sel = QString("cells %1,%2-%3,%4").arg(r0).arg(c0).arg(r1).arg(c1);
  } else if (auto *c = dynamic_cast<TColumnSelection *>(selection)) {
    sel = "columns";
    for (int i : c->getIndices()) sel += " " + QString::number(i);
  } else if (auto *f = dynamic_cast<TFilmstripSelection *>(selection)) {
    sel = "frames";
    for (auto &i : f->getSelectedFids()) sel += " " + QString::fromStdString(i.expand(TFrameId::NO_PAD));
  } else if (selection)
    sel = className(typeid(*selection));
  s["selection"] = sel;
  TFrameHandle *fh  = app()->getCurrentFrame();
  TXshLevel *lv     = app()->getCurrentLevel()->getLevel();
  s["current"] = QString("row %1 column %2 %3 level %4 object %5 sheet %6").arg(fh->getFrame())
                     .arg(app()->getCurrentColumn()->getColumnIndex())
                     .arg(fh->isEditingLevel() ? "frame " + QString::fromStdString(fh->getFid().expand(TFrameId::NO_PAD)) : QString("scene"))
                     .arg(lv ? text(lv->getName()) : QString("none"))
                     .arg(QString::fromStdString(app()->getCurrentObject()->getObjectId().toString()))
                     .arg(sheet() == sc->getTopXsheet() ? "top" : "child");
  s["scene"] = QString("dirty %1").arg(int(app()->getCurrentScene()->getDirtyFlag()));
  const QMimeData *m = QApplication::clipboard()->mimeData();
  // (the core's data are in an envelope of the interface's)
  const auto *core   = dynamic_cast<const ClipboardMimeData *>(m);
  s["clipboard"]     = core && core->getData() ? className(typeid(*core->getData())) : m ? className(typeid(*m)) : QString("empty");
  TUndoManager *u    = TUndoManager::manager();
  const int at       = u->getCurrentHistoryIndex();
  TUndo *item        = at > 0 ? u->getUndoItem(at) : nullptr;
  s["history"] = QString("%1 of %2 %3").arg(at).arg(u->getHistoryCount())
                     .arg(item ? QString::number(item->getHistoryType()) + " " + text(item->getHistoryString()) : QString());
  // (only where there is something to say: older records have neither line)
  const OnionSkinMask mask = app()->getCurrentOnionSkin()->getOnionSkinMask();
  if (mask.isEnabled() || mask.isWholeScene() || !mask.isEmpty()) {
    auto mark = [](int at, double opacity) {
      return " " + QString::number(at) + (opacity < 0 ? QString() : QString("(%1)").arg(qRound(opacity * 100)));
    };
    QString l = QString("%1 %2, fixed").arg(mask.isEnabled() ? "on" : "off").arg(mask.isWholeScene() ? "all" : "one");
    for (int i = 0; i < mask.getFosCount(); ++i) l += mark(mask.getFos(i), mask.getFosOpacity(mask.getFos(i)));
    l += ", moving";
    for (int i = 0; i < mask.getMosCount(); ++i) l += mark(mask.getMos(i), mask.getMosOpacity(mask.getMos(i)));
    s["onion"] = l;
  }
  int from, to, by;
  sc->getProperties()->getPreviewProperties()->getRange(from, to, by);
  if (from <= to) s["range"] = QString("%1 %2 %3").arg(from).arg(to).arg(by);
  // everything the file would say of the sheets (pegbars, fxs, ...)
  const TFilePath tmp((env("DRIVE_WORK") + "/state.xml").toStdWString());
  {
    TOStream os(tmp);
    os.openChild("tnz");
    os.openChild("levelSet");
    sc->getLevelSet()->saveData(os);
    os.closeChild();
    os.openChild("xsheet");
    os << *sc->getTopXsheet();
    os.closeChild();
    os.closeChild();
  }
  std::ifstream f(tmp.getQString().toStdString(), std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  s["file"] = QString::fromStdString(nexttoonz_test::canonicalScene(ss.str()));
  textWindowState(s);
  return s;
}

// ----- the window of the type tool's texts, found by its title and through Qt
// alone, so that builds from before it was a file of its own can be compared

QWidget *textWindow() {
  for (QWidget *w : QApplication::topLevelWidgets())
    if (w->windowTitle() == "Type Tool Text History") return w;
  return nullptr;
}
// on one line
QString oneLine(QString s) { return s.replace('\\', "\\\\").replace('\n', "\\n").replace('\r', "\\r").replace('\t', "\\t"); }
// \n, \t, \r, \\ and \xNN, a byte
QByteArray unescaped(const QString &text) {
  const QByteArray t = text.toUtf8();
  QByteArray r;
  for (int i = 0; i < t.size(); ++i) {
    if (t[i] != '\\' || i + 1 == t.size()) { r += t[i]; continue; }
    const char c = t[++i];
    if (c == 'x') { r += char(t.mid(i + 1, 2).toInt(nullptr, 16)); i += 2; }
    else r += c == 'n' ? '\n' : c == 't' ? '\t' : c == 'r' ? '\r' : c;
  }
  return r;
}
void textWindowState(State &s) {
  QWidget *w = textWindow();
  if (!w) return;
  s["texts"] = w->isVisible() ? "shown" : "hidden";
  auto *tabs = w->findChild<QTabWidget *>();
  auto *list = w->findChild<QListWidget *>();
  auto *edit = w->findChild<QPlainTextEdit *>();
  s["texts text"] = oneLine(edit->toPlainText());
  s["texts tab"]  = tabs->tabText(tabs->currentIndex());
  QStringList l;
  for (QComboBox *c : w->findChildren<QComboBox *>()) l << c->currentText();
  QCheckBox *breaks = w->findChild<QCheckBox *>();
  s["texts choices"] = l.join(" | ") + (breaks->isChecked() ? " [x]" : " [ ]") + (breaks->isEnabled() ? "" : " (off)");
  l.clear();
  for (QPushButton *b : w->findChildren<QPushButton *>()) l << b->text() + (b->isEnabled() ? "" : " (off)");
  s["texts buttons"] = l.join(" | ");
  s["texts entries"] = QString("%1, row %2").arg(list->count()).arg(list->currentRow());
  for (int i = 0; i < list->count(); ++i)
    s[QString("texts entry %1").arg(i, 2, 10, QChar('0'))] = oneLine(list->item(i)->text()) + " <" + oneLine(list->item(i)->toolTip()) + ">";
  // (into a picture of the driver's own, which does not go by the display)
  QWidget *preview = tabs->findChild<QScrollArea *>()->widget();
  QImage picture(preview->size(), QImage::Format_RGB32);
  picture.fill(Qt::magenta);
  preview->render(&picture);
  const QString h = md5(QByteArray(reinterpret_cast<const char *>(picture.constBits()), int(picture.sizeInBytes())));
  s["texts preview"] = QString("%1x%2 %3").arg(picture.width()).arg(picture.height()).arg(h);
  const QString path = env("DRIVE_FILES") + "/" + h + ".png";
  if (!QFile::exists(path)) picture.save(path);
}

struct Driver : QObject {
  QTimer timer, asks;
  QPointer<QFileDialog> given;  // the file dialog that was given a file
  QElapsedTimer quiet, whole;
  QStringList steps, answers;
  QString choice;  // of the context menu that opens next
  QString reply;   // the button for the question that opens next
  QString chosen;  // the file for the file dialog that opens next
  int at    = -1;
  bool busy = false, isMeasuring = false;
  std::set<std::string> misplaced;  // (said once)
  State last;
  std::map<QString, int> signalled;
  TFilmstripSelection *frames = nullptr;

  void count(const QString &n) { ++signalled[n]; }
  void begin() {
    QFile f(env("DRIVE_STEPS"));
    f.open(QIODevice::ReadOnly);
    for (QString l : QString::fromUtf8(f.readAll()).split('\n')) {
      l = l.section('#', 0, 0).trimmed();
      if (l.startsWith("answer ")) answers << l.mid(7);
      else if (!l.isEmpty()) steps << l;
    }
    whole.start();
    quiet.start();
    connect(&timer, &QTimer::timeout, this, [this] { tick(); });
    timer.start(10);
    // (a timer does not fire inside its own call, where a question waits)
    connect(&asks, &QTimer::timeout, this, [this] { dialogs(); });
    asks.start(20);
  }
  void listen() {
    auto *x = app()->getCurrentXsheet();
    connect(x, &TXsheetHandle::xsheetChanged, this, [this] { count("xsheet"); });
    connect(x, &TXsheetHandle::xsheetSwitched, this, [this] { count("xsheetSwitched"); });
    connect(x, &TXsheetHandle::xsheetSoundChanged, this, [this] { count("sound"); });
    auto *s = app()->getCurrentScene();
    connect(s, &TSceneHandle::sceneChanged, this, [this] { count("scene"); });
    connect(s, &TSceneHandle::castChanged, this, [this] { count("cast"); });
    auto *l = app()->getCurrentLevel();
    connect(l, &TXshLevelHandle::xshLevelChanged, this, [this] { count("level"); });
    connect(l, &TXshLevelHandle::xshLevelSwitched, this, [this] { count("levelSwitched"); });
    connect(app()->getCurrentColumn(), &TColumnHandle::columnIndexSwitched, this, [this] { count("column"); });
    connect(app()->getCurrentObject(), &TObjectHandle::objectSwitched, this, [this] { count("object"); });
    connect(app()->getCurrentFrame(), &TFrameHandle::frameSwitched, this, [this] { count("frame"); });
    connect(app()->getCurrentSelection(), &TSelectionHandle::selectionSwitched, this, [this] { count("selection"); });
    connect(app()->getCurrentSelection(), &TSelectionHandle::selectionChanged, this, [this] { count("selectionChanged"); });
  }
  // what is different from the step before
  void changes() {
    // (a drawing gets its regions as it is first shown: not some time later)
    if (getenv("DRIVE_EXACT"))
      if (auto *w = qobject_cast<QOpenGLWidget *>(canvas())) w->grabFramebuffer();
    QString sig;
    for (auto &i : signalled) sig += " " + i.first + (i.second > 1 ? "*" + QString::number(i.second) : QString());
    if (!sig.isEmpty()) say("  signals" + sig);
    signalled.clear();
    State now = state();
    for (auto &i : last) if (!now.count(i.first)) say("  - " + i.first);
    for (auto &i : now) {
      auto b = last.find(i.first);
      if (b != last.end() && b->second == i.second) continue;
      if (i.first != "file") { say(("  " + i.first + ": " + i.second).trimmed().prepend("  ")); continue; }
      const QByteArray t = i.second.toUtf8();
      const QString h    = md5(t);
      say("  file " + h);
      QFile f(env("DRIVE_FILES") + "/" + h + ".txt");
      if (!f.exists() && f.open(QIODevice::WriteOnly)) f.write(QByteArray(t).replace(' ', '\n'));
    }
    last = now;
  }
  // The scene viewer, as the widget it is: what the keys and the pointer do goes
  // through Qt's events alone, so that builds whose viewer has another layout can
  // be compared.
  static QWidget *canvas() {
    for (QWidget *w : QApplication::allWidgets())
      if (w->isVisible() && QString(w->metaObject()->className()) == "SceneViewer") return w;
    return nullptr;
  }
  static Qt::KeyboardModifiers modifiers(const QString &keys) {
    Qt::KeyboardModifiers m = Qt::NoModifier;
    if (keys.contains('s')) m |= Qt::ShiftModifier;
    if (keys.contains('c')) m |= Qt::ControlModifier;
    if (keys.contains('a')) m |= Qt::AltModifier;
    if (keys.contains('k')) m |= Qt::KeypadModifier;
    return m;
  }
  // pixels from the middle of the viewer, y up
  static QPoint place(const QString &xy) {
    return canvas()->rect().center() + QPoint(xy.section(',', 0, 0).toInt(), -xy.section(',', 1).toInt());
  }
  // The key as Qt sends it: first whether the viewer wants it before the
  // shortcuts, then the key itself.
  QString key(const QString &name, const QString &keys, const QString &text) {
    const int k                    = QKeySequence::fromString(name)[0];
    const Qt::KeyboardModifiers m  = modifiers(keys);
    QKeyEvent ask(QEvent::ShortcutOverride, k, m, text), down(QEvent::KeyPress, k, m, text), up(QEvent::KeyRelease, k, m, text);
    ask.ignore();
    QApplication::sendEvent(canvas(), &ask);
    QApplication::sendEvent(canvas(), &down);
    QApplication::sendEvent(canvas(), &up);
    return QString(ask.isAccepted() ? "wanted" : "left to the shortcuts") + (down.isAccepted() ? ", taken" : ", not taken");
  }
  void pointer(QEvent::Type type, Qt::MouseButton button, const QString &xy, Qt::KeyboardModifiers m) {
    // (until 01d2645c2 the viewer took no move that came within 10 ms of another)
    if (type == QEvent::MouseMove) QThread::msleep(12);
    const QPoint p = place(xy);
    QMouseEvent e(type, p, canvas()->mapToGlobal(p), type == QEvent::MouseMove ? Qt::NoButton : button,
                  type == QEvent::MouseButtonRelease ? Qt::NoButton : button, m);
    QApplication::sendEvent(canvas(), &e);
  }
  // the context menu that is open: written down, one item chosen, closed
  bool menu() {
    QMenu *m = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    if (!m) return false;
    QStringList l;
    QAction *chosen = nullptr;
    for (QAction *a : m->actions()) {
      l << (a->isSeparator() ? "-" : (a->isCheckable() ? (a->isChecked() ? "[x]" : "[ ]") : "") + a->text() + (a->menu() ? " >" : "") + (a->isEnabled() ? "" : " (off)"));
      if (!choice.isEmpty() && a->text() == choice) chosen = a;
    }
    say("  MENU " + l.join(" | "));
    m->close();
    if (chosen) { say("  CHOSE " + choice); chosen->trigger(); }
    else if (!choice.isEmpty()) say("  NOT THERE " + choice);
    choice.clear();
    return true;
  }
  void dialogs() {
    if (menu()) return;
    QWidget *m = QApplication::activeModalWidget();
    if (!m) {
      for (QWidget *w : QApplication::topLevelWidgets())
        if (w->isVisible() && QString(w->metaObject()->className()) == "StartupPopup") w->hide();
      return;
    }
    if (m->inherits("DVGui::ProgressDialog")) return;
    if (QString(m->metaObject()->className()) == "LevelCreatePopup") return;  // newlevel's own
    if (auto *d = qobject_cast<QFileDialog *>(m)) {
      if (d == given) return;  // it has its file and is about to close
      say(QString("  ASKED %1 '%2': %3 [%4] suffix '%5'").arg(d->acceptMode() == QFileDialog::AcceptSave ? "where to save" : "for a file")
              .arg(d->windowTitle()).arg(d->selectedFiles().isEmpty() ? QString() : d->selectedFiles().first().section('/', -1))
              .arg(d->nameFilters().join("][")).arg(d->defaultSuffix()));
      if (chosen.isEmpty()) { d->reject(); return; }
      say("  ANSWER " + chosen);
      d->findChild<QLineEdit *>("fileNameEdit")->setText(env("DRIVE_WORK") + "/" + chosen);
      chosen.clear();
      given = d;
      // (not from here: it may ask whether to write over a file)
      QMetaObject::invokeMethod(d, "accept", Qt::QueuedConnection);
      return;
    }
    QStringList l, bs;
    QList<QPushButton *> buttons = m->findChildren<QPushButton *>();
    for (QLabel *x : m->findChildren<QLabel *>()) if (!x->text().isEmpty()) l << x->text();
    for (QPushButton *b : buttons) bs << b->text();
    say("  ASKED " + QString(m->metaObject()->className()) + " '" + m->windowTitle() + "': " +
        l.join(" | ").replace('\n', ' ') + " [" + bs.join("][") + "]");
    QString want = reply;
    reply.clear();
    if (want != "&Yes") given = nullptr;  // not written over: the file dialog stays
    for (const QString &rule : answers)
      if (want.isEmpty() && l.join(" | ").contains(rule.section("=>", 0, 0))) { want = rule.section("=>", 1); break; }
    if (at < 0 && want.isEmpty()) want = "Change Project";
    const QString answer = want;
    if (want.contains("+")) {  // first the n-th of the choices above the buttons
      QRadioButton *choice = m->findChildren<QRadioButton *>().value(want.section("+", 0, 0).toInt() - 1);
      if (choice) choice->setChecked(true);
      want = want.section("+", 1);
    }
    for (QPushButton *b : buttons)
      if (b->text() == want) { say("  ANSWER " + answer); b->click(); return; }
    if (QDialog *d = qobject_cast<QDialog *>(m)) d->reject(); else m->close();
  }

  TXshLevel *level(const QString &n) { return scene()->getLevelSet()->getLevel(n.toStdWString()); }
  static TFrameId fid(const QString &s) {
    QRegExp e("(\\d+)([a-z]?)");
    e.exactMatch(s);
    return TFrameId(e.cap(1).toInt(), e.cap(2));
  }
  void cells(int r0, int c0, int r1, int c1) {
    app()->getCurrentFrame()->setFrame(r0);
    app()->getCurrentColumn()->setColumnIndex(c0);
    TCellSelection *s = viewer()->getCellSelection();
    s->selectNone();
    s->selectCells(r0, c0, r1, c1);
    s->makeCurrent();
  }
  void mouse(XsheetGUI::DragTool *t, int phase, int r, int c, Qt::KeyboardModifiers m) {
    const QPoint p = viewer()->positionToXY(CellPosition(r, c)) + QPoint(3, 3);
    const QEvent::Type ty[] = {QEvent::MouseButtonPress, QEvent::MouseMove, QEvent::MouseButtonRelease};
    QMouseEvent e(ty[phase], p, Qt::LeftButton, Qt::LeftButton, m);
    if (phase == 0) t->onClick(&e); else if (phase == 1) t->onDrag(&e); else t->onRelease(&e);
  }
  // On the widget itself, where a hand would: at a part of the cell (of the
  // first one that is given) and in the middle of the others
  QString onSheet(const char *area, PredefinedRect at, const QStringList &cells, Qt::KeyboardModifiers m) {
    QWidget *w = nullptr;
    for (QWidget *c : viewer()->findChildren<QWidget *>())
      if (QString(c->metaObject()->className()) == area) w = c;
    if (!w) return "no such area";
    const Orientation *o = viewer()->orientation();
    auto send            = [&](QEvent::Type t, const QString &cell, PredefinedRect part) {
      const QPoint p = viewer()->positionToXY(CellPosition(cell.section(',', 0, 0).toInt(), cell.section(',', 1).toInt())) + o->rect(part).center();
      QMouseEvent e(t, p, w->mapToGlobal(p), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                    t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, m);
      QApplication::sendEvent(w, &e);
    };
    send(QEvent::MouseButtonPress, cells.first(), at);
    for (int i = 1; i < cells.size(); ++i) send(QEvent::MouseMove, cells[i], PredefinedRect::CELL_NAME);
    send(QEvent::MouseButtonRelease, cells.last(), cells.size() > 1 ? PredefinedRect::CELL_NAME : at);
    return "";
  }
  // The ruler above (or beside) the cells, as the widget it is
  QWidget *ruler() {
    for (QWidget *w : viewer()->findChildren<QWidget *>())
      if (QString(w->metaObject()->className()) == "XsheetGUI::RowArea") return w;
    return nullptr;
  }
  QPoint onRuler(int row, PredefinedRect part) {
    const Orientation *o = viewer()->orientation();
    QPoint p             = viewer()->positionToXY(CellPosition(row, -1));
    if (o->isVerticalTimeline()) p.setX(0); else p.setY(0);
    return p + o->rect(part).center();
  }
  void pointOnRuler(const QStringList &rows, PredefinedRect part) {
    QWidget *w = ruler();
    auto send  = [&](QEvent::Type t, int row) {
      const QPoint p = onRuler(row, part);
      QMouseEvent e(t, p, w->mapToGlobal(p), t == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                    t == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(w, &e);
    };
    send(QEvent::MouseButtonPress, rows.first().toInt());
    for (int i = 1; i < rows.size(); ++i) send(QEvent::MouseMove, rows[i].toInt());
    send(QEvent::MouseButtonRelease, rows.last().toInt());
  }
  void menuOnRuler(int row, PredefinedRect part) {
    QWidget *w     = ruler();
    const QPoint p = onRuler(row, part);
    w->repaint();  // (it knows the range from then)
    QMouseEvent to(QEvent::MouseMove, p, w->mapToGlobal(p), Qt::NoButton, Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(w, &to);
    QContextMenuEvent e(QContextMenuEvent::Mouse, p, w->mapToGlobal(p));
    QApplication::sendEvent(w, &e);
  }
  QString opacity(int row, bool isFixed, const QString &value) {
    menuOnRuler(row, isFixed ? PredefinedRect::ONION_FIXED_DOT_AREA : PredefinedRect::ONION_DOT_AREA);
    QWidget *popup = nullptr;
    for (QWidget *w : ruler()->findChildren<QWidget *>())
      if (QString(w->metaObject()->className()) == "XsheetGUI::OnionSkinOpacityPopup" && w->isVisible()) popup = w;
    if (!popup) return "no window for it";
    auto *slider = popup->findChild<QSlider *>();
    auto *isAuto = popup->findChild<QCheckBox *>();
    if (value == "auto") {
      if (!isAuto->isChecked()) isAuto->click();
    } else {
      const int n = value.toInt();
      slider->setValue(n > 1 ? n - 1 : 2);
      slider->setValue(n);
    }
    popup->close();
    return "";
  }
  // Until it stops by itself, or so many frames were there. After the fifth of
  // them a click: on the ruler's numbers or in the cells of the first column
  QString played(const char *how, int count, const QString &where = "", int clicked = 0) {
    TFrameHandle *f = app()->getCurrentFrame();
    QStringList rows(QString::number(f->getFrame()));
    QEventLoop loop;
    QObject here;
    connect(f, &TFrameHandle::frameSwitched, &here, [&] {
      const QString row = QString::number(f->getFrame());
      if (rows.last() != row && !(count && rows.size() >= count)) rows << row;
      if (!where.isEmpty() && rows.size() == 5) QTimer::singleShot(0, &here, [&] {
        rows << "click";
        if (where == "numbers") pointOnRuler({QString::number(clicked)}, PredefinedRect::FRAME_LABEL);
        else onSheet("XsheetGUI::CellArea", PredefinedRect::CELL_NAME, {QString::number(clicked) + ",0"}, Qt::NoModifier);
        if (!f->isPlaying()) rows << "stopped";
      });
      if (count && rows.size() >= count) loop.quit();
    });
    connect(f, &TFrameHandle::isPlayingStatusChanged, &here, [&] { if (!f->isPlaying()) loop.quit(); });
    QTimer::singleShot(8000, &loop, [&] { rows << "and on"; loop.quit(); });
    CommandManager::instance()->execute(how);
    if (f->isPlaying()) loop.exec();
    if (f->isPlaying()) CommandManager::instance()->execute(MI_Pause);
    QTimer::singleShot(100, &loop, [&] { loop.quit(); });  // (its thread ends)
    loop.exec();
    say("  played " + rows.join(" "));
    return "";
  }
  static int type(const QString &n) {
    return n == "vector" ? PLI_XSHLEVEL : n == "toonz" ? TZP_XSHLEVEL : n == "raster" ? OVL_XSHLEVEL : n.toInt();
  }
  bool preference(const QString &n, int v) {
    static const std::map<QString, PreferencesItemId> ids = {
        {"autoCreate", EnableAutocreation}, {"inHold", EnableCreationInHoldCells}, {"autoStretch", EnableAutoStretch},
        {"autoRenumber", EnableAutoRenumber}, {"animationSheet", NumberingSystem}, {"deleteShifts", deleteCommandBehavior},
        {"pasteOverwrites", pasteCellsBehavior}, {"dragColumns", DragCellsBehaviour}, {"removeUnused", autoRemoveUnusedLevels},
        {"syncRenumber", syncLevelRenumberWithXsheet}, {"linkName", linkColumnNameWithLevel}, {"moveExpressions", modifyExpressionOnMovingReferences},
        {"onionSkin", onionSkinEnabled}, {"onionPlaying", onionSkinDuringPlayback}, {"rewind", rewindAfterPlayback},
        {"levelType", DefLevelType}, {"cameraSize", newLevelSizeToCameraSizeEnabled}, {"unifyToggles", unifyColumnVisibilityToggles}};
    auto i = ids.find(n);
    if (i == ids.end()) return false;
    Preferences *p = Preferences::instance();
    static const QStringList ints = {"deleteShifts", "pasteOverwrites", "dragColumns", "levelType", "animationSheet"};
    if (ints.contains(n)) p->setValue(i->second, v, false); else p->setValue(i->second, v != 0, false);
    return true;
  }
  // What a hand does in the window of the type tool's texts.
  QString texts(const QString &what, const QString &value) {
    QWidget *w = textWindow();
    if (!w) return "no window";
    auto *list = w->findChild<QListWidget *>();
    auto *tabs = w->findChild<QTabWidget *>();
    static const QStringList combos = {"font", "style", "size", "format"};
    if (what == "button") {
      for (QPushButton *b : w->findChildren<QPushButton *>())
        if (b->text() == value) { if (!b->isEnabled()) return "off"; b->click(); return ""; }
      return "no such button";
    } else if (what == "text") {  // instead of the one there
      auto *edit = w->findChild<QPlainTextEdit *>();
      edit->selectAll();
      edit->insertPlainText(QString::fromUtf8(unescaped(value)));
    } else if (what == "row") list->setCurrentRow(value.toInt());
    else if (what == "tab") tabs->setCurrentIndex(value == tabs->tabText(1) ? 1 : 0);
    else if (what == "linebreaks") w->findChild<QCheckBox *>()->setChecked(value != "0");
    else if (what == "kept") {  // the file where the tool keeps the texts, after the draft's timer
      QEventLoop loop;
      QTimer::singleShot(500, &loop, [&loop] { loop.quit(); });
      loop.exec();
      QFile f((ToonzFolder::getMyModuleDir() + TFilePath("typetool.ini")).getQString());
      if (!f.open(QIODevice::ReadOnly)) return "no such file";
      return oneLine(QString::fromUtf8(f.readAll()));
    } else if (combos.contains(what)) {
      QComboBox *c = w->findChildren<QComboBox *>().value(combos.indexOf(what));
      const int i  = c->findText(value);
      if (i >= 0) {
        c->setCurrentIndex(i);
        QMetaObject::invokeMethod(c, "activated", Q_ARG(int, i));
      } else if (c->isEditable()) {
        c->lineEdit()->setText(value);
        QMetaObject::invokeMethod(c->lineEdit(), "editingFinished");
      } else return "no such choice";
    } else return "the driver does not know this";
    return "";
  }
  void seen(const QString &what, int points, int steps) {
    auto *m        = new Seen;
    auto *x        = dynamic_cast<SceneViewer *>(canvas());
    // as large as the screen lets it be; once, for after a second time nothing more is seen of it
    static bool isLarge = false;
    if (!isLarge) x->window()->setGeometry(x->window()->screen()->availableGeometry());
    isLarge = true;
    for (int i = 0; i < 20; ++i) QApplication::processEvents(QEventLoop::AllEvents, 50);
    m->window      = ((NSView *)canvas()->window()->winId()).window;
    m->what        = QString("seen, %1, %2 x %3").arg(what).arg(x->width()).arg(x->height()).toStdString();
    const QPoint c = canvas()->mapToGlobal(canvas()->rect().center());
    m->where       = [=](int) { return CGRectMake(c.x() - 100, c.y() - 100, 200, 200); };
    m->isPan        = what == "pan";
    m->act          = [=](int i) {
      const QEvent::Type type = i == -1 ? QEvent::MouseButtonPress : i == -2 ? QEvent::MouseButtonRelease : QEvent::MouseMove;
      const Qt::MouseButton b = m->isPan ? Qt::MiddleButton : Qt::LeftButton;
      const int k             = std::max(i, 0), at = points * k;
      const QPoint p          = canvas()->rect().center() + (m->isPan ? QPoint(at, -at / 2) : QPoint(points * (k % 20) - 10 * points, -int(60 * std::sin(0.7 * k))));
      QMouseEvent e(type, p, canvas()->mapToGlobal(p), i >= 0 ? Qt::NoButton : b, i == -2 ? Qt::NoButton : b, Qt::NoModifier);
      QApplication::sendEvent(canvas(), &e);
    };
    isMeasuring = true;
    m->measure(steps, [=] {
      Driver *me      = this;
      me->isMeasuring = me->busy = false;
      me->quiet.restart();
      delete m;  // and this with it
    });
  }
  QString run(const QString &step) {
    const QStringList a = step.split(' ', Qt::SkipEmptyParts);
    const QString v     = a[0];
    // The viewer learns the scale of the level when it paints, which a window
    // behind others may not have done since the last step.
    static const QStringList hands = {"key", "type", "press", "hover", "double", "menu"};
    if (hands.contains(v)) {
      auto *w = qobject_cast<QOpenGLWidget *>(canvas());
      if (!w) return "no viewer";
      w->grabFramebuffer();
    }
    auto I = [&](int i) { return a.value(i).toInt(); };
    if (v == "do") {
      QAction *act = CommandManager::instance()->getAction(a.value(1).toUtf8().constData());
      if (!act) return "no such command";
      if (!act->isEnabled()) return "disabled";
      CommandManager::instance()->execute(a.value(1).toUtf8().constData());
    } else if (v == "seen") {  // seen <pan|stroke> <points> <steps>: until it is on screen (seen.h)
      seen(a.value(1), I(2), I(3));
    } else if (v == "undo") { if (!TUndoManager::manager()->undo()) return "nothing"; }
    else if (v == "redo") { if (!TUndoManager::manager()->redo()) return "nothing"; }
    else if (v == "cells") cells(I(1), I(2), I(3), I(4));
    else if (v == "current") { app()->getCurrentFrame()->setFrame(I(1)); app()->getCurrentColumn()->setColumnIndex(I(2)); }
    else if (v == "columns") {
      TColumnSelection *s = viewer()->getColumnSelection();
      s->selectNone();
      app()->getCurrentColumn()->setColumnIndex(I(1));
      for (int i = 1; i < a.size(); ++i)  // (beside the other application: what is not there would get an undo of its deletion)
        if (!getenv("DRIVE_EXACT") || I(i) < sheet()->getColumnCount()) s->selectColumn(I(i), true);
      s->makeCurrent();
    } else if (v == "keyframes") {  // keyframes <row>,<column>...: those, whether there is one or not
      TKeyframeSelection *s = viewer()->getKeyframeSelection();
      s->selectNone();
      app()->getCurrentFrame()->setFrame(a.value(1).section(',', 0, 0).toInt());
      app()->getCurrentColumn()->setColumnIndex(a.value(1).section(',', 1).toInt());
      for (int i = 1; i < a.size(); ++i) s->select(a[i].section(',', 0, 0).toInt(), a[i].section(',', 1).toInt());
      s->makeCurrent();
    } else if (v == "rename") {  // rename <level|-> <frame> [<level|-> <frame>]...: the selected cells, as typed; several: a column each
      QList<TXshCell> to;
      for (int i = 1; i + 1 < a.size(); i += 2) {
        TXshLevel *l = level(a[i]);
        to << (l ? TXshCell(l, fid(a[i + 1])) : TXshCell());
      }
      TCellSelection *s = viewer()->getCellSelection();
      if (to.size() == 1) s->renameCells(to[0]); else s->renameMultiCells(to);
    } else if (v == "frames") {  // frames <level> <frame>...
      TXshLevel *l = level(a.value(1));
      if (!l) return "no such level";
      std::vector<TFrameId> there;  // (others cannot be selected)
      for (int i = 2; i < a.size(); ++i)
        if (l->getSimpleLevel() && l->getSimpleLevel()->isFid(fid(a[i]))) there.push_back(fid(a[i]));
      if (there.empty()) return "no such frame";
      app()->getCurrentLevel()->setLevel(l);
      app()->getCurrentFrame()->setFid(there.front());
      if (!frames) frames = new TFilmstripSelection;
      frames->selectNone();
      for (auto &f : there) frames->select(f, true);
      frames->makeCurrent();
    } else if (v == "addframes") {  // addframes <from> <to> <step>: the popup's OK
      TXshSimpleLevel *l = app()->getCurrentLevel()->getSimpleLevel();
      if (!l) return "no level";
      TDrawingCmd::addFrames(l, I(1), I(2), I(3), app()->getXsheetCmdContext());
    } else if (v == "put") {  // put <row> <column> <level|-> <frame> <count>: no undo
      TXshLevel *l = level(a.value(3));
      for (int i = 0; i < I(5); ++i) sheet()->setCell(I(1) + i, I(2), l ? TXshCell(l, fid(a[4])) : TXshCell());
      sheet()->updateFrameCount();
      app()->getCurrentXsheet()->notifyXsheetChanged();
    } else if (v == "lock") { if (!sheet()->getColumn(I(1))) return "no column"; sheet()->getColumn(I(1))->lock(I(2)); }
    else if (v == "name") sheet()->getStageObject(TStageObjectId::ColumnId(I(1)))->setName(a.value(2).toStdString());
    else if (v == "expression") {  // expression <column> <text>: of its Y
      TDoubleParam *p = sheet()->getStageObject(TStageObjectId::ColumnId(I(1)))->getParam(TStageObject::T_Y);
      TDoubleKeyframe k;
      k.m_frame = 0; k.m_type = TDoubleKeyframe::Expression; k.m_expressionText = step.section(' ', 2).toStdString();
      p->setKeyframe(k);
      ExpressionReferenceManager::instance()->init();
      app()->getCurrentXsheet()->notifyXsheetChanged();
    } else if (v == "extend") {  // extend <r0> <c0> <r1> <c1> <insert> <upwards> <row>...
      cells(I(1), I(2), I(3), I(4));
      std::unique_ptr<XsheetGUI::DragTool> t(XsheetGUI::DragTool::makeLevelExtenderTool(viewer(), I(5), I(6)));
      const int c = I(2);
      t->onClick(CellPosition(I(6) ? I(1) - 1 : I(3) + 1, c));
      for (int i = 7; i < a.size(); ++i) t->onDrag(CellPosition(I(i), c));
      t->onRelease(CellPosition(I(a.size() - 1), c));
    } else if (v == "move") {  // move <r0> <c0> <r1> <c1> <keys|-> <row,column>...
      cells(I(1), I(2), I(3), I(4));
      Qt::KeyboardModifiers m = Qt::NoModifier;
      if (a[5].contains('s')) m |= Qt::ShiftModifier;
      if (a[5].contains('c')) m |= Qt::ControlModifier;
      if (a[5].contains('a')) m |= Qt::AltModifier;
      // (beside the other application: a hand cannot take hold of cells that are all empty)
      if (getenv("DRIVE_EXACT")) {
        bool isEmpty = true;
        for (int r = I(1); r <= I(3); ++r)
          for (int c = I(2); c <= I(4); ++c) isEmpty = isEmpty && sheet()->getCell(r, c).isEmpty();
        if (isEmpty) return "nothing there to hold";
      }
      std::unique_ptr<XsheetGUI::DragTool> t(XsheetGUI::DragTool::makeLevelMoverTool(viewer()));
      mouse(t.get(), 0, I(1), I(2), m);
      int r = 0, c = 0;
      for (int i = 6; i < a.size(); ++i) mouse(t.get(), 1, r = a[i].section(',', 0, 0).toInt(), c = a[i].section(',', 1).toInt(), m);
      mouse(t.get(), 2, r, c, m);
    } else if (v == "point" || v == "grab") {  // point|grab <keys|-> <row,column>...: in the cell, or by its handle
      return onSheet("XsheetGUI::CellArea", v == "grab" ? PredefinedRect::DRAG_AREA : PredefinedRect::CELL_NAME, a.mid(2), modifiers(a.value(1)));
    } else if (v == "toggle") {  // toggle <eye|lock> <column>
      return onSheet("XsheetGUI::ColumnArea", a.value(1) == "lock" ? PredefinedRect::LOCK_AREA : PredefinedRect::PREVIEW_LAYER_AREA, {"0," + a.value(2)}, Qt::NoModifier);
    } else if (v == "mark") {  // mark <fixed|moving> <row>...: the onion skin's, on the ruler; from the current row, it is that which moves
      pointOnRuler(a.mid(2), a.value(1) == "fixed" ? PredefinedRect::ONION_FIXED_DOT_AREA : PredefinedRect::ONION_DOT_AREA);
    } else if (v == "opacity") {  // opacity <fixed|moving> <row> <percent|auto>: of the mark there, in its popup
      return opacity(I(2), a.value(1) == "fixed", a.value(3));
    } else if (v == "ruler") {  // ruler <row> <item>: of its context menu
      choice = step.section(' ', 2);
      menuOnRuler(I(1), PredefinedRect::PLAY_RANGE);
      if (!choice.isEmpty()) { choice.clear(); return "no menu"; }
    } else if (v == "range") {  // range <row>...: what is played, by one of its ends
      int from, to, by;
      scene()->getProperties()->getPreviewProperties()->getRange(from, to, by);
      if (from > to) from = 0, to = sheet()->getFrameCount() - 1;
      if (to < 0 || (I(1) != from && I(1) != to)) return "not an end of it";
      pointOnRuler(a.mid(1), PredefinedRect::PLAY_RANGE);
    } else if (v == "played") {  // played <once|loop> [<count> [<numbers|cells> <row>]]: the rows, one after the other; loop: so many; a click there on the way
      return played(a.value(1) == "loop" ? MI_Loop : MI_Play, I(2), a.value(3), I(4));
    } else if (v == "key") {  // key <name> <keys|-> [<text>]
      return key(a.value(1), a.value(2), a.value(3));
    } else if (v == "type") {  // type <text>: a key each
      for (const QChar &c : step.section(' ', 1)) key(c.toUpper(), c.isUpper() ? "s" : "-", c);
    } else if (v == "clipboard") QApplication::clipboard()->setText(step.section(' ', 1));
    else if (v == "press" || v == "hover") {  // press <l|m|r> <keys|-> <x,y>...: down, through the points, up; hover: no button
      const bool down          = v == "press";
      const Qt::MouseButton b  = !down ? Qt::NoButton : a[1] == "m" ? Qt::MiddleButton : a[1] == "r" ? Qt::RightButton : Qt::LeftButton;
      const int first          = down ? 3 : 2;
      const auto m             = modifiers(a.value(first - 1));
      if (down) pointer(QEvent::MouseButtonPress, b, a[first], m);
      for (int i = down ? first + 1 : first; i < a.size(); ++i) pointer(QEvent::MouseMove, b, a[i], m);
      if (down) pointer(QEvent::MouseButtonRelease, b, a.last(), m);
    } else if (v == "double") pointer(QEvent::MouseButtonDblClick, Qt::LeftButton, a.value(1), Qt::NoModifier);
    else if (v == "menu") {  // menu <x,y> [<item>]: the context menu there
      choice         = step.section(' ', 2);
      const QPoint p = place(a.value(1));
      QContextMenuEvent e(QContextMenuEvent::Mouse, p, canvas()->mapToGlobal(p));
      QApplication::sendEvent(canvas(), &e);
      if (!choice.isEmpty()) { choice.clear(); return "no menu"; }
    } else if (v == "option") {  // option <property>=<value>: of the current tool, as its options bar does
      TTool *t           = app()->getCurrentTool()->getTool();
      const QString name = step.section(' ', 1).section('=', 0, 0), value = step.section('=', 1);
      // (the type tool has two groups and does not say where they end)
      const int groups = t->getName() == "T_Type" ? 2 : 1000;
      for (int i = 0; i < groups; ++i) {
        TPropertyGroup *g = t->getProperties(i);
        if (!g) break;
        if (TProperty *p = g->getProperty(name.toStdString())) {
          if (auto *e = dynamic_cast<TEnumProperty *>(p)) e->setValue(value.toStdWString());
          else if (auto *b = dynamic_cast<TBoolProperty *>(p)) b->setValue(value != "0");
          else if (auto *d = dynamic_cast<TDoubleProperty *>(p)) d->setValue(value.toDouble());
          else if (auto *n = dynamic_cast<TIntProperty *>(p)) n->setValue(value.toInt());
          else if (auto *d = dynamic_cast<TDoublePairProperty *>(p)) d->setValue({value.section(',', 0, 0).toDouble(), value.section(',', 1).toDouble()});
          else if (auto *n = dynamic_cast<TIntPairProperty *>(p)) n->setValue({value.section(',', 0, 0).toInt(), value.section(',', 1).toInt()});
          else return "a kind of property the driver does not know";
          t->onPropertyChanged(name.toStdString());
          return "";
        }
      }
      return "no such property";
    } else if (v == "style" || v == "newstyle" || v == "newpage" || v == "namestyle" || v == "namepage" ||
               v == "color" || v == "wheel") {
      // style <id>; newstyle <page>; newpage; namestyle <name>: of the current one; namepage <page> <name>;
      // color <r,g,b,a>...: of the current style, dragged from the one to the other; wheel <h,s,v>...: the same
      TPaletteHandle *h = app()->getPaletteController()->getCurrentLevelPalette();
      if (!h->getPalette()) return "no palette";
      if (v == "style") h->setStyleIndex(I(1), true);  // (PageViewer::setCurrentStyleIndex())
      else if (v == "newstyle") PaletteCmd::createStyle(h, h->getPalette()->getPage(I(1)));
      else if (v == "newpage") PaletteCmd::addPage(h);
      else if (v == "namestyle") PaletteCmd::renamePaletteStyle(h, step.section(' ', 1).toStdWString());
      else if (v == "namepage") PaletteCmd::renamePalettePage(h, I(1), step.section(' ', 2).toStdWString());
      else {
        using StyleEditorGUI::ColorModel;
        StyleEditor *editor = nullptr;
        for (QWidget *w : QApplication::allWidgets())
          if (auto *e = dynamic_cast<StyleEditor *>(w)) if (e->isVisible() || !editor) editor = e;
        if (!editor) return "no style editor";
        const std::string all = step.section(' ', 1).toStdString();
        const char *at        = all.c_str();
        ColorModel color;
        color.setTPixel(h->getStyle()->getMainColor());
        for (int n[4]; nextNumbers(at, n, v == "color" ? 4 : 3);) {
          if (v == "color") color.setTPixel(TPixel32(n[0], n[1], n[2], n[3]));
          else {
            color.setValue(StyleEditorGUI::eHue, n[0]);
            color.setValue(StyleEditorGUI::eSaturation, n[1]);
            color.setValue(StyleEditorGUI::eValue, n[2]);
          }
          while (*at == ' ') ++at;
          for (bool isDragging : {true, false})
            if (isDragging || !*at)
              if (!QMetaObject::invokeMethod(editor, "onColorChanged", Qt::DirectConnection,
                                             Q_ARG(ColorModel, color), Q_ARG(bool, isDragging)))
                return "the style editor did not take it";
        }
      }
      say(QString("  palette %1").arg(QString::fromStdString(paletteState(*h))));
    } else if (v == "reply") {  // reply <button>: to the question that opens next
      reply = step.section(' ', 1);
    } else if (v == "file") {  // file <name>: for the file dialog that opens next
      chosen = step.section(' ', 1);
    } else if (v == "write") {  // write <name> <content>
      QFile f(env("DRIVE_WORK") + "/" + a.value(1));
      if (!f.open(QIODevice::WriteOnly)) return "not written";
      f.write(unescaped(step.section(' ', 2)));
    } else if (v == "fill") {  // fill <name> <bytes>
      QFile f(env("DRIVE_WORK") + "/" + a.value(1));
      if (!f.open(QIODevice::WriteOnly)) return "not written";
      f.write(QByteArray(I(2), 'a'));
    } else if (v == "read") {  // read <name>
      QFile f(env("DRIVE_WORK") + "/" + a.value(1));
      if (!f.open(QIODevice::ReadOnly)) return "no such file";
      return oneLine(QString::fromUtf8(f.readAll()));
    } else if (v == "texts") {  // the type tool's window of texts
      return texts(a.value(1), step.section(' ', 2));
    } else if (v == "movecolumns") {  // movecolumns <grabbed> <column>...: of the selection
      const bool isExact  = getenv("DRIVE_EXACT") != nullptr;
      TColumnSelection *s = viewer()->getColumnSelection();
      const int from      = s->isEmpty() ? I(1) : *s->getIndices().begin();
      // (beside the other application: as ColumnArea::mousePressEvent, and no
      // place beyond the last column, where an empty one would be left)
      if (isExact && sheet()->isColumnEmpty(I(1))) return "nothing there to hold";
      if (isExact) app()->getCurrentColumn()->setColumnIndex(I(1));
      std::unique_ptr<XsheetGUI::DragTool> t(XsheetGUI::DragTool::makeColumnMoveTool(viewer()));
      mouse(t.get(), 0, 0, I(1), Qt::NoModifier);
      int to = I(1);
      for (int i = 2; i < a.size(); ++i) {
        to = I(i);
        const std::set<int> now = s->getIndices();
        if (isExact && !now.empty())
          to = std::min(to, I(1) - from + *now.begin() + sheet()->getColumnCount() - 1 - *now.rbegin());
        mouse(t.get(), 1, 0, to, Qt::NoModifier);
      }
      mouse(t.get(), 2, 0, to, Qt::NoModifier);
    } else if (v == "load") {  // load <file of the project>...: into the cells, from where they are, from the current one on
      IoCmd::LoadResourceArguments args;
      for (const QString &f : a.mid(1)) args.resourceDatas.push_back(scene()->decodeFilePath(TFilePath(f.toStdWString())));
      args.importPolicy  = IoCmd::LoadResourceArguments::LOAD;
      args.renamePolicy  = IoCmd::LoadResourceArguments::RenamePolicy::NEVER;
      args.convertPolicy = IoCmd::LoadResourceArguments::ConvertPolicy::NEVER;
      args.expose        = true;
      return QString::number(IoCmd::loadResources(args, false));
    } else if (v == "import") {  // import <file of the work folder>...: a copy of it in the project; of a sequence all
      IoCmd::LoadResourceArguments args;
      for (const QString &f : a.mid(1)) {
        TFilePath path((env("DRIVE_WORK") + "/" + f).toStdWString());
        if (path.getDots() == "..") path = path.withFrame(TFrameId::EMPTY_FRAME);
        args.resourceDatas.push_back(path);
      }
      args.importPolicy  = IoCmd::LoadResourceArguments::IMPORT;
      args.renamePolicy  = IoCmd::LoadResourceArguments::RenamePolicy::NEVER;
      args.convertPolicy = IoCmd::LoadResourceArguments::ConvertPolicy::NEVER;
      args.expose        = true;
      IoCmd::loadResources(args, false);
      return "";
    } else if (v == "duplicate") {  // duplicate <file> <as>: of the work folder, or a folder
      const QString work = env("DRIVE_WORK") + "/";
      QDir().mkpath(QFileInfo(work + a.value(2)).path());
      return QFile::copy(work + a.value(1), work + a.value(2)) ? "" : "not copied";
    } else if (v == "newlevel") {  // newlevel <type> <name> <from> <to> <step> <inc>
      CommandManager::instance()->execute(MI_NewLevel);
      LevelCreatePopup *p = nullptr;
      for (QWidget *w : QApplication::topLevelWidgets()) if (auto *q = dynamic_cast<LevelCreatePopup *>(w)) p = q;
      if (!p) return "no popup";
      p->m_levelTypeOm->setCurrentIndex(p->m_levelTypeOm->findData(type(a.value(1))));
      p->m_nameFld->setText(a.value(2));
      p->m_fromFld->setValue(I(3)); p->m_toFld->setValue(I(4)); p->m_stepFld->setValue(I(5)); p->m_incFld->setValue(I(6));
      p->m_widthFld->setValue(2.0); p->m_heightFld->setValue(1.0); p->m_dpiFld->setValue(40.0);
      const bool ok = p->apply();
      p->close();
      return ok ? "true" : "false";
    } else if (v == "newdefault") {  // newdefault <type>: its command, and OK as the popup comes up
      const QString kind = a.value(1);
      CommandManager::instance()->execute(kind == "vector" ? MI_NewVectorLevel : kind == "toonz" ? MI_NewToonzRasterLevel : MI_NewRasterLevel);
      LevelCreatePopup *p = nullptr;
      for (QWidget *w : QApplication::topLevelWidgets()) if (auto *q = dynamic_cast<LevelCreatePopup *>(w)) p = q;
      if (!p) return "no popup";
      // (from here on what newlevel left there stays)
      p->m_fromFld->setValue(1); p->m_toFld->setValue(1); p->m_stepFld->setValue(1); p->m_incFld->setValue(1);
      const bool ok = p->apply();
      p->close();
      return ok ? "true" : "false";
    } else if (v == "preset") {  // preset <frame rate>: a preset that has it, chosen in the output settings
      const TFilePath folder = TEnv::getConfigDir() + "outputpresets";
      if (!QDir().mkpath(QString::fromStdWString(folder.getWideString()))) return "no folder of presets";
      QFile f(QString::fromStdWString((folder + "driven.txt").getWideString()));
      if (!f.open(QIODevice::WriteOnly)) return "not written";
      f.write(QString("<outputsettingspreset>\n  <frameRate>\n    %1\n  </frameRate>\n</outputsettingspreset>\n").arg(a.value(1)).toUtf8());
      f.close();
      CommandManager::instance()->execute(MI_OutputSettings);
      QWidget *p = nullptr;
      for (QWidget *w : QApplication::topLevelWidgets()) if (w->isVisible() && QString(w->metaObject()->className()) == "OutputSettingsPopup") p = w;
      if (!p) return "no popup";
      bool isChosen = false;
      for (QComboBox *c : p->findChildren<QComboBox *>())
        if (c->findText("driven") > 0) {
          c->setCurrentIndex(c->findText("driven"));
          isChosen = QMetaObject::invokeMethod(p, "onPresetSelected", Qt::DirectConnection, Q_ARG(QString, QString("driven")));
        }
      p->close();
      f.remove();
      if (!isChosen) return "no such preset";
      return QString::number(scene()->getProperties()->getOutputProperties()->getFrameRate());
    } else if (v == "namecolumn") {  // namecolumn <column> [<text>]: as RenameColumnField, with undo
      if (sheet()->isColumnEmpty(I(1))) return "nothing";
      TStageObjectCmd::rename(TStageObjectId::ColumnId(I(1)), step.section(' ', 2).toStdString(), app()->getCurrentXsheet());
      app()->getCurrentScene()->setDirtyFlag(true);
      app()->getCurrentXsheet()->notifyXsheetChanged();
    } else if (v == "removelevel") {
      TXshLevel *l = level(a.value(1));
      if (!l) return "no such level";
      return LevelCmd::removeLevelFromCast(l, nullptr, true) ? "true" : "false";
    } else if (v == "tool") app()->getCurrentTool()->setTool(a.value(1));
    else if (v == "draw") {  // draw <x0> <y0> <x1> <y1>: a stroke of the current tool, as SceneViewer::onPress
      TTool *t = app()->getCurrentTool()->getTool();
      if (!t || !t->isEnabled()) return "tool not enabled";
      t->setViewer(app()->getActiveViewer());
      if (t->preLeftButtonDown()) { t = app()->getCurrentTool()->getTool(); if (!t || !t->isEnabled()) return "tool not enabled now"; t->setViewer(app()->getActiveViewer()); }
      TMouseEvent e;
      e.m_buttons = TMouseEvent::LeftButton; e.m_button = TMouseEvent::LeftButton;
      const TPointD p(I(1), I(2)), q(I(3), I(4));
      app()->getCurrentTool()->setToolBusy(true);
      t->leftButtonDown(p, e);
      for (int i = 1; i <= 4; ++i) t->leftButtonDrag(p + (i / 4.0) * (q - p), e);
      t->leftButtonUp(q, e);
      app()->getCurrentTool()->setToolBusy(false);
    } else if (v == "pref") { if (!preference(a.value(1), a.value(1) == "levelType" ? type(a.value(2)) : I(2))) return "no such preference"; }
    else if (v == "flip") viewer()->flipOrientation();
    else if (v == "look") {  // look <name>: a picture of the viewer
      if (!qobject_cast<QOpenGLWidget *>(canvas())->grabFramebuffer().save(env("DRIVE_FILES") + "/" + a.value(1) + ".png")) return "not saved";
    }
    else if (v == "save") return IoCmd::saveScene(TFilePath((env("DRIVE_WORK") + "/" + a.value(1)).toStdWString()), 0) ? "true" : "false";
    else if (v == "saveall") return IoCmd::saveScene(TFilePath((env("DRIVE_WORK") + "/" + a.value(1)).toStdWString()), 0) && IoCmd::saveNonSceneFiles() ? "true" : "false";
    else return "unknown step";
    return "";
  }
  void tick() {
    if (whole.elapsed() > (at < 0 ? 300 : env("DRIVE_LIMIT").toInt()) * 1000) { say("TIMEOUT"); _exit(3); }
    if (busy) { quiet.restart(); return; }
    if (at < 0) {
      if (!scene() || text(scene()->getSceneName()) != env("DRIVE_SCENE")) { quiet.restart(); return; }
      if (quiet.elapsed() < 2500) return;
      // (the viewer becomes the current one when the mouse enters it)
      for (QWidget *w : QApplication::allWidgets())
        if (auto *x = dynamic_cast<XsheetViewer *>(w)) if (x->isVisible()) app()->setCurrentXsheetViewer(x);
      for (QWidget *w : QApplication::allWidgets())
        if (auto *x = dynamic_cast<SceneViewer *>(w)) if (x->isVisible() && !app()->getActiveViewer()) app()->setActiveViewer(x);
      if (!viewer() || !app()->getActiveViewer()) { say("NO XSHEET OR SCENE VIEWER"); _exit(4); }
      // The viewer learns the size of a pixel, which the vector brush smooths by, when it paints;
      // a window behind others may not have painted yet.
      // And always the same view: by itself the viewer fits the camera to its size, which goes by the
      // display that is the main one.
      if (auto *x = dynamic_cast<SceneViewer *>(app()->getActiveViewer())) {
        // The view's origin a point right of and below rect().center(), where the steps' 0,0 is, whether the
        // viewer is an even or an odd number of points wide: half a point more and a stroke is another.
        // DRIVE_RATIO: on a screen that has so many pixels to a point
        if (!env("DRIVE_RATIO").isEmpty())
          for (QScreen *s : QGuiApplication::screens())
            if (s->devicePixelRatio() == env("DRIVE_RATIO").toDouble() && x->devicePixelRatioF() != s->devicePixelRatio()) {
              x->window()->showNormal();
              x->window()->move(s->availableGeometry().topLeft());
              QElapsedTimer moved;
              moved.start();
              while (moved.elapsed() < 1500) QApplication::processEvents(QEventLoop::AllEvents, 50);
              break;
            }
        const double ratio = x->devicePixelRatioF();
        const TAffine view = TTranslation(0.5 * ratio * (x->QWidget::width() % 2), -0.5 * ratio * (x->QWidget::height() % 2)) * TScale(2 * ratio);
        for (int mode : {SceneViewer::SCENE_VIEWMODE, SceneViewer::LEVEL_VIEWMODE}) x->setViewMatrix(view, mode);
        x->grabFramebuffer();
        fprintf(stderr, "driver: viewer %d x %d, a pixel of %g\n", x->width(), x->height(), x->getPixelSize());
      }
      // (the other application always does)
      if (getenv("DRIVE_EXACT")) preference("cameraSize", 1);
      listen();
      whole.restart();  // a slow launch does not count against the steps
      say("START"); changes(); at = 0; quiet.restart(); return;
    }
    if (quiet.elapsed() < 30) return;  // what a step leaves for the event loop
    busy = true;
    QMetaObject::invokeMethod(this, [this] { next(); }, Qt::QueuedConnection);
  }
  void next() {
    if (at > 0) changes();
    if (at > 0) {  // an image the cache would take for another (known issues 99, 157)
      QStringList bad;
      for (const std::string &id : TImageCache::instance()->misplacedAddresses())
        if (misplaced.insert(id).second) bad << QString::fromStdString(id);
      if (!bad.isEmpty()) say("  CACHE misplaced " + bad.join(' '));
    }
    if (at >= steps.size()) { say("DONE"); _exit(0); }
    say(steps[at]);
    const QString r = run(steps[at]);
    if (!r.isEmpty()) say("  returned " + r);
    ++at;
    if (isMeasuring) return;  // goes on when it is done
    busy = false;
    quiet.restart();
  }
};

void start() {
  unsetenv("DYLD_INSERT_LIBRARIES");
  if (env("DRIVE_STEPS").isEmpty() || out) return;
  out = fopen(getenv("DRIVE_LOG"), "w");
  if (!out) return;
  // (the system's file dialogs are out of the driver's reach)
  QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  // no place in the Dock, and the focus stays where it is
  [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
  (new Driver)->begin();
}
}  // namespace
Q_COREAPP_STARTUP_FUNCTION(start)
