// What the tools ask of the interface (tools/toolservices.h), in the Qt
// program: message boxes, menus, cursors, icons, the settings' file.

#include "tools/toolservices.h"
#include "stylepickertool.h"
#include "typetool.h"
#include "typetoolwindow.h"
#include "tools/cursormanager.h"
#include "tools/strokeselection.h"
#include "tools/tool.h"
#include "tools/toolhandlecore.h"

#include "toonzqt/dvdialog.h"
#include "toonzqt/gutil.h"
#include "toonzqt/icongenerator.h"
#include "toonzqt/paramfield.h"

#include "toonz/customvectorbrushexporter.h"
#include "toonz/toonzfolders.h"
#include "toonz/toonzscene.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txshlevel.h"
#include "toonz/txshlevelhandlecore.h"

#include "tsystem.h"
#include "tthread.h"
#include "tvectorimage.h"

#include <QApplication>
#include <QCursor>
#include <QFileDialog>
#include <QImage>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QSettings>
#include <QToolTip>

namespace {

QString toQString(const std::wstring &s) { return QString::fromStdWString(s); }

// A half goes up, below zero too, as qRound() has it.
int toPixels(double x) { return tfloor(x + 0.5); }

//-----------------------------------------------------------------------------

// Opened by a press: the release takes the item it is on, if any, else the
// one that was highlighted first.
class DragMenu final : public QMenu {
public:
  QAction *choose() {
    QAction *chosen = exec(QCursor::pos());
    return chosen ? chosen : defaultAction();
  }

protected:
  void mouseReleaseEvent(QMouseEvent *e) override {
    QMenu::mouseReleaseEvent(e);
    hide();
  }
};

//-----------------------------------------------------------------------------

// Warn about unusually large brushes without preventing their use.
constexpr TINT64 RecommendedCustomVectorBrushBytes = 32 * 1024;

QString normalizeBrushName(QString name) {
  name = name.trimmed();
  if (name.endsWith(".pli", Qt::CaseInsensitive)) {
    name.chop(4);
    name = name.trimmed();
  }
  return name;
}

QString validateBrushName(const QString &name) {
  if (name.isEmpty()) return QObject::tr("Please enter a brush name.");
  if (name == "." || name == "..")
    return QObject::tr("Please enter a valid brush name.");
  if (name.endsWith('.') || name.endsWith(' '))
    return QObject::tr("A brush name cannot end with a dot or a space.");

  const QString invalidCharacters = "\\/:*?\"<>|";
  for (const QChar character : name) {
    if (character.unicode() < 32 || invalidCharacters.contains(character))
      return QObject::tr(
          "A brush name cannot contain \\ / : * ? \" < > | or control "
          "characters.");
  }

  const QString deviceName = name.section('.', 0, 0).toUpper();
  if (deviceName == "CON" || deviceName == "PRN" || deviceName == "AUX" ||
      deviceName == "NUL" ||
      ((deviceName.startsWith("COM") || deviceName.startsWith("LPT")) &&
       deviceName.size() == 4 && deviceName.at(3) >= '1' &&
       deviceName.at(3) <= '9'))
    return QObject::tr("That brush name is reserved by the operating system.");

  if (!TFilePath(name + ".pli").getFrame().isNoFrame())
    return QObject::tr("A brush name cannot end with a numbered frame suffix.");

  return QString();
}

QString suggestedBrushName() {
  TXshLevel *level = TTool::getApplication()->getCurrentLevel()->getLevel();
  QString name = level ? QString::fromStdWString(level->getName()) : QString();

  QString sanitized;
  const QString invalidCharacters = "\\/:*?\"<>|";
  sanitized.reserve(name.size());
  for (const QChar character : name) {
    sanitized.append(character.unicode() < 32 ||
                             invalidCharacters.contains(character)
                         ? QChar('_')
                         : character);
  }
  sanitized = sanitized.trimmed();
  while (sanitized.endsWith('.')) sanitized.chop(1);
  if (sanitized.isEmpty()) sanitized = QStringLiteral("custom");
  return sanitized + QStringLiteral("_brush");
}

//-----------------------------------------------------------------------------

void saveVectorSelectionTo(StrokeSelection *selection, bool chooseDestination) {
  const TVectorImageP vi        = selection->getImage();
  const std::set<int> &selected = selection->getSelection();
  if (!vi || selected.empty()) return;

  std::vector<int> indexes(selected.begin(), selected.end());
  for (int index : indexes) {
    if (index < 0 || index >= static_cast<int>(vi->getStrokeCount())) {
      DVGui::error(QObject::tr(
          "The vector selection is no longer valid. Please select it again."));
      return;
    }
  }

  TVectorImageP selectedImage;
  {
    TThread::MutexLocker lock(vi->getMutex());
    selectedImage = vi->splitImage(indexes, false);
  }
  if (!selectedImage || selectedImage->getStrokeCount() == 0) return;

  QWidget *parent = QApplication::activeWindow();
  const TFilePath brushFolder =
      ToonzFolder::getLibraryFolder() + "vector brushes";
  TFilePath destination;

  if (chooseDestination) {
    TSceneHandleCore *sceneHandle = selection->getSceneHandle();
    TFilePath initialFolder       = brushFolder;
    TXshLevel *level = TTool::getApplication()->getCurrentLevel()->getLevel();
    if (level && !level->getPath().isEmpty()) {
      TFilePath levelPath = level->getPath();
      if (sceneHandle && sceneHandle->getScene())
        levelPath = sceneHandle->getScene()->decodeFilePath(levelPath);
      if (!levelPath.isEmpty()) initialFolder = levelPath.getParentDir();
    }

    const TFilePath initialPath =
        initialFolder + TFilePath(suggestedBrushName() + ".pli");
    QString fileName = QFileDialog::getSaveFileName(
        parent, QObject::tr("Save Vector Selection As"),
        initialPath.getQString(), QObject::tr("OpenToonz Vector Level (*.pli)"),
        nullptr, QFileDialog::DontConfirmOverwrite);
    if (fileName.isEmpty()) return;

    destination = TFilePath(fileName);
    if (QString::fromStdString(destination.getType())
            .compare("pli", Qt::CaseInsensitive) != 0)
      destination = TFilePath(destination.getWideString() + L".pli");
  } else {
    QString proposedName = suggestedBrushName();
    QString brushName;
    while (brushName.isEmpty()) {
      bool accepted = false;
      QString input = QInputDialog::getText(
          parent, QObject::tr("Save as Custom Vector Brush"),
          QObject::tr("Brush name:"), QLineEdit::Normal, proposedName,
          &accepted);
      if (!accepted) return;

      input               = normalizeBrushName(input);
      const QString error = validateBrushName(input);
      if (!error.isEmpty()) {
        DVGui::warning(error);
        proposedName = input;
        continue;
      }
      brushName = input;
    }
    destination = brushFolder + TFilePath(brushName + ".pli");
  }

  bool appendToDestination = false;
  if (TFileStatus(destination).doesExist()) {
    const QString question =
        chooseDestination
            ? QObject::tr("The file '%1' already exists.")
                  .arg(destination.getQString())
            : QObject::tr("The custom vector brush '%1' already exists.")
                  .arg(QString::fromStdWString(destination.getWideName()));
    const int choice =
        DVGui::MsgBox(question, QObject::tr("Overwrite"), QObject::tr("Append"),
                      QObject::tr("Cancel"), 2, parent);
    if (choice != 1 && choice != 2) return;
    appendToDestination = choice == 2;
  }

  const TFilePath destinationFolder = destination.getParentDir();
  const bool installsCustomBrush    = destinationFolder == brushFolder;

  TTool *tool = TTool::getApplication()->getCurrentTool()->getTool();
  const TFrameId sourceFrameId = tool ? tool->getCurrentFid() : TFrameId(1);

  CustomVectorBrushExporter::Source source;
  source.preferredFirstFrame = sourceFrameId;
  source.frames.emplace_back(sourceFrameId, selectedImage);

  CustomVectorBrushExporter::PreparedFile prepared;
  std::wstring errorMessage;
  if (!CustomVectorBrushExporter::prepare(source, destinationFolder, prepared,
                                          errorMessage)) {
    DVGui::error(QString::fromStdWString(errorMessage));
    return;
  }

  if (installsCustomBrush &&
      prepared.serializedBytes > RecommendedCustomVectorBrushBytes) {
    const TINT64 sizeInKilobytes = (prepared.serializedBytes + 1023) / 1024;
    const QString question =
        QObject::tr(
            "This custom vector brush is %1 KB, above the recommended size "
            "of 32 KB. Large vector brushes may reduce drawing and rendering "
            "performance. Continue?")
            .arg(sizeInKilobytes);
    if (DVGui::MsgBox(question, QObject::tr("Continue"), QObject::tr("Cancel"),
                      1, parent) != 1) {
      CustomVectorBrushExporter::discard(prepared);
      return;
    }
  }

  if (appendToDestination && !CustomVectorBrushExporter::prepareAppend(
                                 source, destination, prepared, errorMessage)) {
    CustomVectorBrushExporter::discard(prepared);
    DVGui::error(QString::fromStdWString(errorMessage));
    return;
  }

  if (!CustomVectorBrushExporter::commit(prepared, destination, errorMessage)) {
    CustomVectorBrushExporter::discard(prepared);
    DVGui::error(QString::fromStdWString(errorMessage));
    return;
  }

  FolderListenerManager::instance()->notifyFolderChanged(destinationFolder);
}

//=============================================================================

class ToolServicesQt final : public TToolServices {
public:
  void ask(const std::wstring &question,
           const std::vector<std::wstring> &buttons, int defaultButton,
           std::function<void(int)> answer) override {
    std::vector<QString> texts;
    for (const std::wstring &button : buttons)
      texts.push_back(toQString(button));
    answer(DVGui::MsgBox(DVGui::QUESTION, toQString(question), texts,
                         defaultButton));
  }

  void askRemembered(const RememberedQuestion &question,
                     std::function<void(int, bool)> answer) override {
    QStringList buttons;
    for (const std::wstring &button : question.buttons)
      buttons << toQString(button);
    std::unique_ptr<DVGui::MessageAndCheckboxDialog> dialog(
        DVGui::createMsgandCheckbox(DVGui::WARNING,
                                    toQString(question.question),
                                    toQString(question.remember), buttons,
                                    question.defaultButton, Qt::Unchecked));
    dialog->setWindowTitle(toQString(question.title));
    const int button = dialog->exec();
    answer(button, dialog->getChecked());
  }

  void choose(const std::vector<std::wstring> &items, int current,
              std::function<void(int)> answer) override {
    int chosen = -1;
    {
      DragMenu menu;
      for (int i = 0; i < (int)items.size(); ++i) {
        QAction *action = menu.addAction(toQString(items[i]));
        action->setData(i);
        if (i == current) {
          menu.setDefaultAction(action);
          menu.setActiveAction(action);
        }
      }
      if (QAction *action = menu.choose()) chosen = action->data().toInt();
    }
    answer(chosen);
  }

  void warn(const std::wstring &title, const std::wstring &text) override {
    QMessageBox::warning(QApplication::activeWindow(), toQString(title),
                         toQString(text));
  }

  std::unique_ptr<TypeToolWindow> makeTypeToolWindow(TypeTool &tool) override {
    return newTypeToolWindow(tool);
  }

  void showHint(const std::wstring &text, int msecs) override {
    QToolTip::showText(QCursor::pos(), toQString(text), nullptr, QRect(),
                       msecs);
  }

  void saveVectorBrush(StrokeSelection *selection) override {
    saveVectorSelectionTo(
        selection, QApplication::keyboardModifiers() & Qt::ShiftModifier);
  }

  void saveVectorSelectionAs(StrokeSelection *selection) override {
    saveVectorSelectionTo(selection, true);
  }

  void handlePendingEvents(bool userInputToo) override {
    QApplication::processEvents(userInputToo
                                    ? QEventLoop::AllEvents
                                    : QEventLoop::ExcludeUserInputEvents);
  }

  void levelIconsChanged(TXshLevel *level,
                         const std::vector<TFrameId> &fids) override {
    invalidateIcons(level, fids);
  }
  void splineIconChanged(TStageObjectSpline *spline) override {
    IconGenerator::instance()->invalidate(spline);
  }
  void sceneIconChanged() override {
    IconGenerator::instance()->invalidateSceneIcon();
  }

  TRaster32P cursorPicture(int cursorId, double devPixRatio,
                           TPointD &hotSpot) override {
    const QCursor cursor = getToolCursor(cursorId);
    QImage image         = cursor.pixmap().toImage();
    if (image.isNull()) return TRaster32P();
    image = image.convertToFormat(QImage::Format_ARGB32);

    // the size it has as a cursor
    const double scale = devPixRatio / image.devicePixelRatio();
    image.setDevicePixelRatio(1);
    if (scale != 1)
      image = image.scaled(toPixels(image.width() * scale),
                           toPixels(image.height() * scale));

    const QPointF hot = QPointF(cursor.hotSpot()) * devPixRatio;
    hotSpot           = TPointD(hot.x(), image.height() - hot.y());
    return TRaster32P(image.width(), image.height(), image.bytesPerLine() / 4,
                      (TPixel32 *)image.bits(), false)
        ->clone();
  }

  bool savedFlag(const std::string &name, bool defaultValue) override {
    return QSettings()
        .value(QString::fromStdString(name), defaultValue)
        .toBool();
  }
  void saveFlag(const std::string &name, bool value) override {
    QSettings().setValue(QString::fromStdString(name), value);
  }
};

//-----------------------------------------------------------------------------

struct Installer {
  Installer() {
    TToolServices::install(new ToolServicesQt);  // for good

    // Lets Fx Settings pick color indexes from the viewer
    StringParamField::setStylePickHandler(
        [](TFx *fx, std::function<void(int)> onPicked) {
          StylePickerTool::instance()->startOneShot(fx, onPicked);
        });
  }
} installer;

}  // namespace
