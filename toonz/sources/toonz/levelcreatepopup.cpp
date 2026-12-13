

#include "levelcreatepopup.h"

// Tnz6 includes
#include "menubarcommandids.h"
#include "tapp.h"
#include "formatsettingspopups.h"

// TnzTools includes
#include "tools/toolhandle.h"

// TnzQt includes
#include "toonzqt/menubarcommand.h"
#include "toonzqt/gutil.h"
#include "toonzqt/doublefield.h"

// TnzTools includes
#include "tools/assistant.h"
#include "tools/editassistantstool.h"

// TnzLib includes
#include "toonz/toonzscene.h"
#include "toonz/tlevelcmd.h"
#include "toonz/txshleveltypes.h"
#include "toonz/sceneproperties.h"
#include "toonz/childstack.h"
#include "toonz/levelset.h"
#include "toonz/namebuilder.h"
#include "toonz/tcamera.h"
#include "toonz/tscenehandle.h"
#include "toonz/tpalettehandle.h"
#include "toonz/preferences.h"
#include "toonz/palettecontroller.h"
#include "toonz/tproject.h"
#include "toutputproperties.h"

// TnzCore includes
#include "tsystem.h"
#include "tmetaimage.h"
#include "filebrowsermodel.h"

// Qt includes
#include <QHBoxLayout>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QMainWindow>
#include <QRegularExpressionValidator>
#include <QRegularExpression>

using namespace DVGui;

//=============================================================================
/*! \class LevelCreatePopup
    \brief The LevelCreatePopup class provides a modal dialog to create a new
   level.

    Inherits \b Dialog.
*/
//-----------------------------------------------------------------------------

LevelCreatePopup::LevelCreatePopup()
    : Dialog(TApp::instance()->getMainWindow(), true, true, "LevelCreate") {
  setWindowTitle(tr("New Level"));

  m_nameFld     = new LineEdit(this);
  m_fromFld     = new DVGui::IntLineEdit(this);
  m_toFld       = new DVGui::IntLineEdit(this);
  m_stepFld     = new DVGui::IntLineEdit(this);
  m_incFld      = new DVGui::IntLineEdit(this);
  m_levelTypeOm = new QComboBox();

  m_pathFld     = new FileField(nullptr);
  m_widthLabel  = new QLabel(tr("Width:"));
  m_widthFld    = new DVGui::MeasuredDoubleLineEdit(nullptr);
  m_heightLabel = new QLabel(tr("Height:"));
  m_heightFld   = new DVGui::MeasuredDoubleLineEdit(nullptr);
  m_dpiLabel    = new QLabel(tr("DPI:"));
  m_dpiFld      = new DoubleLineEdit(nullptr, 66.76);

  m_rasterFormatLabel = new QLabel(tr("Format:"));
  m_rasterFormatOm    = new QComboBox();
  m_frameFormatBtn    = new QPushButton(tr("Frame Format"));

  auto *okBtn     = new QPushButton(tr("OK"), this);
  auto *cancelBtn = new QPushButton(tr("Cancel"), this);
  auto *applyBtn  = new QPushButton(tr("Apply"), this);

  // Replace QRegExp with QRegularExpression
  // Exclude all characters which cannot fit in a filepath (Windows).
  // Dots are also prohibited since they are internally managed by Toonz.
  QRegularExpression rx(R"([^\\/:?*."<>|]+)");
  m_nameFld->setValidator(new QRegularExpressionValidator(rx, this));

  m_levelTypeOm->addItem(tr("Toonz Vector Level"), PLI_XSHLEVEL);
  m_levelTypeOm->addItem(tr("Toonz Raster Level"), TZP_XSHLEVEL);
  m_levelTypeOm->addItem(tr("Raster Level"), OVL_XSHLEVEL);
  m_levelTypeOm->addItem(tr("Scan Level"), TZI_XSHLEVEL);
  m_levelTypeOm->addItem(tr("Assistants Level"), META_XSHLEVEL);

  if (Preferences::instance()->getUnits() == "pixel") {
    m_widthFld->setMeasure("camera.lx");
    m_heightFld->setMeasure("camera.ly");
  } else {
    m_widthFld->setMeasure("level.lx");
    m_heightFld->setMeasure("level.ly");
  }

  m_widthFld->setRange(0.1, std::numeric_limits<double>::max());
  m_heightFld->setRange(0.1, std::numeric_limits<double>::max());
  m_dpiFld->setRange(0.1, std::numeric_limits<double>::max());

  m_rasterFormatOm->addItem("tif", "tif");
  m_rasterFormatOm->addItem("png", "png");
  m_rasterFormatOm->setCurrentIndex(m_rasterFormatOm->findData(
      Preferences::instance()->getDefRasterFormat()));

  okBtn->setDefault(true);

  // Layout
  m_topLayout->setContentsMargins(0, 0, 0, 0);
  m_topLayout->setSpacing(0);

  auto *guiLay = new QGridLayout();
  guiLay->setContentsMargins(10, 10, 10, 10);
  guiLay->setVerticalSpacing(10);
  guiLay->setHorizontalSpacing(5);

  // Name
  guiLay->addWidget(new QLabel(tr("Name:")), 0, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_nameFld, 0, 1, 1, 4);

  // From-To
  guiLay->addWidget(new QLabel(tr("From:")), 1, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_fromFld, 1, 1);
  guiLay->addWidget(new QLabel(tr("To:")), 1, 2,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_toFld, 1, 3);

  // Step-Increment
  guiLay->addWidget(new QLabel(tr("Step:")), 2, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_stepFld, 2, 1);
  guiLay->addWidget(new QLabel(tr("Increment:")), 2, 2,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_incFld, 2, 3);

  // Type
  guiLay->addWidget(new QLabel(tr("Type:")), 3, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_levelTypeOm, 3, 1, 1, 3);

  // Save In
  guiLay->addWidget(new QLabel(tr("Save In:")), 4, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_pathFld, 4, 1, 1, 4);

  // Format options (for Raster/Scan levels)
  guiLay->addWidget(m_rasterFormatLabel, 5, 0,
                    Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_rasterFormatOm, 5, 1, Qt::AlignLeft);
  guiLay->addWidget(m_frameFormatBtn, 5, 2, 1, 2, Qt::AlignLeft);

  // Width - Height
  guiLay->addWidget(m_widthLabel, 6, 0, Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_widthFld, 6, 1);
  guiLay->addWidget(m_heightLabel, 6, 2, Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_heightFld, 6, 3);

  // DPI
  guiLay->addWidget(m_dpiLabel, 7, 0, Qt::AlignRight | Qt::AlignVCenter);
  guiLay->addWidget(m_dpiFld, 7, 1);

  guiLay->setColumnStretch(0, 0);
  guiLay->setColumnStretch(1, 0);
  guiLay->setColumnStretch(2, 0);
  guiLay->setColumnStretch(3, 0);
  guiLay->setColumnStretch(4, 1);

  m_topLayout->addLayout(guiLay, 1);

  m_buttonLayout->setContentsMargins(0, 0, 0, 0);
  m_buttonLayout->setSpacing(30);
  {
    m_buttonLayout->addStretch(1);
    m_buttonLayout->addWidget(okBtn, 0);
    m_buttonLayout->addWidget(applyBtn, 0);
    m_buttonLayout->addWidget(cancelBtn, 0);
    m_buttonLayout->addStretch(1);
  }

  // Modern signal-slot connections using function pointers
  connect(m_levelTypeOm, QOverload<int>::of(&QComboBox::currentIndexChanged),
          this, &LevelCreatePopup::onLevelTypeChanged);
  connect(m_frameFormatBtn, &QPushButton::clicked, this,
          &LevelCreatePopup::onFrameFormatButton);
  connect(okBtn, &QPushButton::clicked, this, &LevelCreatePopup::onOkBtn);
  connect(cancelBtn, &QPushButton::clicked, this, &QDialog::reject);
  connect(applyBtn, &QPushButton::clicked, this,
          &LevelCreatePopup::onApplyButton);

  setSizeWidgetEnable(false);
  setRasterWidgetVisible(false);
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::updatePath() {
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
  TFilePath defaultPath =
      scene->getDefaultLevelPath(getLevelType()).getParentDir();
  m_pathFld->setPath(toQString(defaultPath));
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::nextName() {
  const auto nameBuilder =
      std::unique_ptr<NameBuilder>(NameBuilder::getBuilder(L""));

  std::wstring levelName;

  // Select a different unique level name in case it already exists (either in
  // scene or on disk)
  while (true) {
    levelName = nameBuilder->getNext();
    if (!levelExists(levelName)) {
      break;
    }
  }

  m_nameFld->setText(QString::fromStdWString(levelName));
}

//-----------------------------------------------------------------------------

bool LevelCreatePopup::levelExists(const std::wstring &levelName) {
  ToonzScene *scene   = TApp::instance()->getCurrentScene()->getScene();
  TLevelSet *levelSet = scene->getLevelSet();

  TFilePath parentDir(m_pathFld->getPath().toStdWString());
  TFilePath fp = scene->getDefaultLevelPath(getLevelType(), levelName)
                     .withParentDir(parentDir);
  TFilePath actualFp = scene->decodeFilePath(fp);

  if (TSystem::doesExistFileOrLevel(actualFp)) {
    return true;
  }

  if (TXshLevel *level = levelSet->getLevel(levelName)) {
    // Even if the level exists in the scene cast, it can be replaced if it is
    // unused
    if (Preferences::instance()->isAutoRemoveUnusedLevelsEnabled() &&
        !scene->getChildStack()->getTopXsheet()->isLevelUsed(level)) {
      return false;
    }
    return true;
  }

  return false;
}

//-----------------------------------------------------------------------------
void LevelCreatePopup::showEvent(QShowEvent *event) {
  Dialog::showEvent(event);
  update();
  nextName();
  m_nameFld->setFocus();

  if (Preferences::instance()->getUnits() == "pixel") {
    m_dpiFld->hide();
    m_dpiLabel->hide();
    m_widthFld->setDecimals(0);
    m_heightFld->setDecimals(0);
  } else {
    m_dpiFld->show();
    m_dpiLabel->show();
    m_widthFld->setDecimals(4);
    m_heightFld->setDecimals(4);
  }
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::setSizeWidgetEnable(bool isEnable) {
  m_widthLabel->setEnabled(isEnable);
  m_heightLabel->setEnabled(isEnable);
  m_widthFld->setEnabled(isEnable);
  m_heightFld->setEnabled(isEnable);
  m_dpiLabel->setEnabled(isEnable);
  m_dpiFld->setEnabled(isEnable);
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::setRasterWidgetVisible(bool isVisible) {
  m_rasterFormatLabel->setVisible(isVisible);
  m_rasterFormatOm->setVisible(isVisible);
  m_frameFormatBtn->setVisible(isVisible);
  updateGeometry();
}

//-----------------------------------------------------------------------------

int LevelCreatePopup::getLevelType() const {
  return m_levelTypeOm->currentData().toInt();
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::onLevelTypeChanged(int index) {
  int type = m_levelTypeOm->itemData(index).toInt();

  setSizeWidgetEnable(type == OVL_XSHLEVEL || type == TZP_XSHLEVEL);
  setRasterWidgetVisible(type == OVL_XSHLEVEL || type == TZI_XSHLEVEL);

  updatePath();

  std::wstring levelName = m_nameFld->text().toStdWString();
  // Check if the name already exists or if it is a 1-letter name
  // One-letter names are most likely created automatically so
  // this ensures that automatically created names don't skip a letter.
  if (levelExists(levelName) || levelName.length() == 1) {
    nextName();
  }
  m_nameFld->setFocus();
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::onOkBtn() {
  if (apply()) {
    close();
  } else {
    m_nameFld->setFocus();
  }
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::onApplyButton() {
  if (apply()) {
    nextName();
  }
  m_nameFld->setFocus();
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::onFrameFormatButton() {
  // Tentatively use the preview output settings
  ToonzScene *scene = TApp::instance()->getCurrentScene()->getScene();
  if (!scene) return;

  std::string ext = m_rasterFormatOm->currentData().toString().toStdString();
  openFormatSettingsPopup(this, ext, nullptr,
                          &scene->getProperties()->formatTemplateFIdForInput());
}

//-----------------------------------------------------------------------------

// The assistant that a new level begins with when Auto-Switch & Keep is
// enabled and a type is memorized.
static TImageP createDefaultAssistant() {
  if (!isEditAssistantsAutoSwitchAndKeepEnabled()) return TImageP();
  QString defType = Preferences::instance()->getDefAssistantType();
  if (defType.isEmpty()) return TImageP();
  TStringId typeId = TStringId::find(defType.toStdString());
  if (!TMetaObject::findType(typeId)) return TImageP();
  TMetaObjectP object(new TMetaObject(typeId));
  TAssistantBase *assistant = object->getHandler<TAssistantBase>();
  if (!assistant) return TImageP();
  assistant->setDefaults();
  assistant->move(TPointD(0, 0));
  TMetaImage *metaImage = new TMetaImage();
  TImageP img(metaImage);
  TMetaImage::Writer writer(*metaImage);
  writer->push_back(object);
  return img;
}

//-----------------------------------------------------------------------------

bool LevelCreatePopup::apply() {
  TApp *app                    = TApp::instance();
  const TXsheetCmdContext &ctx = app->getXsheetCmdContext();
  ToonzScene *scene            = app->getCurrentScene()->getScene();

  TLevelCmd::TNewLevel params;
  params.type = getLevelType();
  params.from = static_cast<int>(m_fromFld->getValue());
  params.to   = static_cast<int>(m_toFld->getValue());
  params.inc  = static_cast<int>(m_incFld->getValue());
  params.step = static_cast<int>(m_stepFld->getValue());
  params.dpi  = m_dpiFld->getValue();
  params.resolution =
      TDimension(std::max(tround(m_widthFld->getValue() * params.dpi), 1),
                 std::max(tround(m_heightFld->getValue() * params.dpi), 1));
  params.folder = TFilePath(m_pathFld->getPath().toStdWString());
  params.format = m_rasterFormatOm->currentData().toString().toStdString();
  if (params.type == META_XSHLEVEL)
    params.firstImage = createDefaultAssistant();

  params.name = m_nameFld->text().toStdWString();
  // Remove leading and trailing whitespace
  auto start = params.name.find_first_not_of(L' ');
  if (start == std::wstring::npos)
    params.name.clear();
  else
    params.name = params.name.substr(
        start, params.name.find_last_not_of(L' ') - start + 1);

  if (!params.name.empty() &&
      isReservedFileName_message(QString::fromStdWString(params.name)))
    return false;

  bool nameTaken;
  const TCmdResult check = TLevelCmd::checkNewLevel(params, ctx, nameTaken);
  if (!check) {
    error(QString::fromStdWString(check.error));
    if (nameTaken) m_nameFld->selectAll();
    return false;
  }

  const TFilePath folder = scene->decodeFilePath(params.folder);
  const bool newFolder   = !TFileStatus(folder).doesExist();
  if (newFolder) {
    QString question = tr("Folder %1 doesn't exist.\nDo you want to create it?")
                           .arg(toQString(folder));
    int ret = DVGui::MsgBox(question, QObject::tr("Yes"), QObject::tr("No"));
    if (ret == 0 || ret == 2) return false;
  }

  const TCmdResult result = TLevelCmd::createLevel(params, ctx);
  if (newFolder && TFileStatus(folder).doesExist())
    DvDirModel::instance()->refreshFolder(folder.getParentDir());
  if (!result) {
    error(QString::fromStdWString(result.error));
    return false;
  }

  if (params.type == TZP_XSHLEVEL || params.type == OVL_XSHLEVEL)
    DvDirModel::instance()->refreshFolder(
        TLevelCmd::getNewLevelPath(params, scene).getParentDir());

  // Change the current image but don't change the current frame or column
  // (both notify the image change to the tool).
  // Need to verify that the correct tool is set.
  app->getCurrentTool()->onImageChanged(
      static_cast<TImage::Type>(app->getCurrentImageType()));

  return true;
}

//-----------------------------------------------------------------------------

void LevelCreatePopup::update() {
  updatePath();

  Preferences *pref = Preferences::instance();
  if (pref->getUnits() == "pixel") {
    m_widthFld->setMeasure("camera.lx");
    m_heightFld->setMeasure("camera.ly");
  } else {
    m_widthFld->setMeasure("level.lx");
    m_heightFld->setMeasure("level.ly");
  }

  if (pref->isNewLevelSizeToCameraSizeEnabled()) {
    TCamera *currCamera =
        TApp::instance()->getCurrentScene()->getScene()->getCurrentCamera();
    TDimensionD camSize = currCamera->getSize();
    m_widthFld->setValue(camSize.lx);
    m_heightFld->setValue(camSize.ly);
    m_dpiFld->setValue(currCamera->getDpi().x);
  } else {
    m_widthFld->setValue(pref->getDefLevelWidth());
    m_heightFld->setValue(pref->getDefLevelHeight());
    m_dpiFld->setValue(pref->getDefLevelDpi());
  }

  int levelType = pref->getDefLevelType();
  int index     = m_levelTypeOm->findData(levelType);
  if (index >= 0) {
    m_levelTypeOm->setCurrentIndex(index);
  }
}

//-----------------------------------------------------------------------------

OpenPopupCommandHandler<LevelCreatePopup> openLevelCreatePopup(MI_NewLevel);
