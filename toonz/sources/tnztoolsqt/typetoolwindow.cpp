// The type tool's text history: the window where texts are edited, chosen
// again, brought from files and saved (TypeToolWindow, typetool.h).

#include "typetool.h"
#include "typetoolwindow.h"

#include "tnzqt.h"
#include "ttextoutlines.h"
#include "toonzqt/dvdialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIntValidator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QTextCodec>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

using namespace TypeToolText;

namespace {

constexpr qint64 cTextImportWarningSize = 1024 * 1024;

QString toQString(const std::wstring &s) { return QString::fromStdWString(s); }

QStringList toQStrings(const std::vector<std::wstring> &strings) {
  QStringList out;
  for (const std::wstring &s : strings) out.append(toQString(s));
  return out;
}

//---------------------------------------------------------
//
// The history's files
//
//---------------------------------------------------------

bool saveTextSource(const QString &fileName, const QString &source,
                    QString &error) {
  QSaveFile file(fileName);
  const QByteArray bytes = source.toUtf8();
  if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() ||
      !file.commit()) {
    error = file.errorString();
    return false;
  }
  error.clear();
  return true;
}

std::vector<TypeToolTextEntry> mergeHistory(
    const std::vector<TypeToolTextEntry> &loaded,
    const std::vector<TypeToolTextEntry> &current) {
  std::vector<TypeToolTextEntry> result;
  for (const std::vector<TypeToolTextEntry> *entries : {&loaded, &current})
    for (const TypeToolTextEntry &entry : *entries) {
      const bool duplicate = std::any_of(result.begin(), result.end(),
                                         [&](const TypeToolTextEntry &saved) {
                                           return sameTextEntry(entry, saved);
                                         });
      if (!duplicate && (int)result.size() < cTextHistoryLimit)
        result.push_back(entry);
    }
  return result;
}

QByteArray serializeHistory(const std::vector<TypeToolTextEntry> &entries) {
  QJsonArray array;
  for (const TypeToolTextEntry &entry : entries) {
    QJsonObject font;
    font.insert(QStringLiteral("family"), toQString(entry.font.family));
    font.insert(QStringLiteral("style"), toQString(entry.font.style));
    font.insert(QStringLiteral("size"), toQString(entry.font.size));
    QJsonObject item;
    item.insert(QStringLiteral("source"), toQString(entry.source));
    item.insert(QStringLiteral("format"),
                toQString(textFormatName(entry.format)));
    item.insert(QStringLiteral("preserveLineBreaks"),
                entry.preserveSourceLineBreaks);
    item.insert(QStringLiteral("font"), font);
    array.append(item);
  }
  QJsonObject object;
  object.insert(QStringLiteral("format"),
                QStringLiteral("OpenToonzTypeToolHistory"));
  object.insert(QStringLiteral("version"), 1);
  object.insert(QStringLiteral("entries"), array);
  return QJsonDocument(object).toJson(QJsonDocument::Indented);
}

bool deserializeHistory(const QByteArray &bytes,
                        std::vector<TypeToolTextEntry> &entries,
                        QString &error) {
  auto invalid = [&error](const char *message) {
    error = QCoreApplication::translate("TypeToolTextHistoryPopup", message);
    return false;
  };
  QTextCodec::ConverterState state;
  QTextCodec::codecForName("UTF-8")->toUnicode(bytes.constData(), bytes.size(),
                                               &state);
  if (state.invalidChars || state.remainingChars)
    return invalid(
        QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                          "The history file contains invalid UTF-8 text."));
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject())
    return invalid(
        QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                          "The history file is not a valid JSON object."));
  const QJsonObject object = document.object();
  if (object.value(QStringLiteral("format")).toString() !=
          QStringLiteral("OpenToonzTypeToolHistory") ||
      !object.value(QStringLiteral("version")).isDouble() ||
      object.value(QStringLiteral("version")).toDouble() != 1 ||
      !object.value(QStringLiteral("entries")).isArray())
    return invalid(
        QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                          "The file is not a supported Type Tool history."));
  const QJsonArray array = object.value(QStringLiteral("entries")).toArray();
  if (array.size() > cTextHistoryLimit)
    return invalid(QT_TRANSLATE_NOOP(
        "TypeToolTextHistoryPopup",
        "The history file exceeds the Recent Text entry limit."));
  std::vector<TypeToolTextEntry> loaded;
  for (const QJsonValue &value : array) {
    if (!value.isObject())
      return invalid(
          QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                            "The history file contains an invalid entry."));
    const QJsonObject item = value.toObject();
    const QJsonObject font = item.value(QStringLiteral("font")).toObject();
    const QString format   = item.value(QStringLiteral("format")).toString();
    if (!item.value(QStringLiteral("source")).isString() ||
        item.value(QStringLiteral("source")).toString().isEmpty() ||
        (format != QStringLiteral("PlainText") &&
         format != QStringLiteral("Markdown")) ||
        !item.value(QStringLiteral("preserveLineBreaks")).isBool() ||
        !font.value(QStringLiteral("family")).isString() ||
        !font.value(QStringLiteral("style")).isString() ||
        !font.value(QStringLiteral("size")).isString())
      return invalid(
          QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                            "The history file contains an invalid entry."));
    TypeToolTextEntry entry;
    entry.source = normalizedText(
        item.value(QStringLiteral("source")).toString().toStdWString());
    entry.format = textFormatFromName(format.toStdWString());
    entry.preserveSourceLineBreaks =
        item.value(QStringLiteral("preserveLineBreaks")).toBool();
    entry.font.family =
        font.value(QStringLiteral("family")).toString().toStdWString();
    entry.font.style =
        font.value(QStringLiteral("style")).toString().toStdWString();
    entry.font.size =
        font.value(QStringLiteral("size")).toString().toStdWString();
    if (!entry.font.size.empty() && !fontSizeFrom(entry.font.size))
      return invalid(
          QT_TRANSLATE_NOOP("TypeToolTextHistoryPopup",
                            "The history file contains an invalid font size."));
    loaded.push_back(entry);
  }
  // Publish only after every entry has passed validation.
  entries = mergeHistory(loaded, {});
  error.clear();
  return true;
}

//---------------------------------------------------------

class TypeToolTextPreview final : public QWidget {
  Q_DECLARE_TR_FUNCTIONS(TypeToolTextPreview)
  bool m_supported = true;
  std::vector<QPainterPath> m_paths;
  QRectF m_bounds;

public:
  explicit TypeToolTextPreview(QWidget *parent) : QWidget(parent) {}

  void setEntry(const TypeToolTextEntry &entry, bool vertical) {
    TTextOutlines::Layout layout;
    const TTextOutlines::Service *service = TTextOutlines::service();
    m_supported =
        service && service->layOut(outlineDocument(entry, vertical), layout);
    m_paths.clear();
    for (const TTextOutlines::Path &path : layout.paths)
      m_paths.push_back(TnzQt::toQPainterPath(path));
    m_bounds = QRectF(QPointF(layout.bounds.x0, -layout.bounds.y1),
                      QPointF(layout.bounds.x1, -layout.bounds.y0));
    const int width =
        std::min(16777215.0, std::max(200.0, std::ceil(m_bounds.width()) + 24));
    const int height = std::min(
        16777215.0, std::max(100.0, std::ceil(m_bounds.height()) + 24));
    setMinimumSize(width, height);
    resize(width, height);
    update();
  }

protected:
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    painter.setPen(Qt::black);
    if (!m_supported) {
      painter.drawText(rect().adjusted(12, 12, -12, -12), Qt::TextWordWrap,
                       tr("Formatted Markdown is unavailable in this build."));
      return;
    }
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.translate(12 - m_bounds.left(), 12 - m_bounds.top());
    for (const QPainterPath &path : m_paths) painter.drawPath(path);
  }
};

class TypeToolTextHistoryPopup final : public DVGui::Dialog {
  Q_DECLARE_TR_FUNCTIONS(TypeToolTextHistoryPopup)

  TypeTool *m_tool;
  TypeToolTextHistory &m_history;
  QListWidget *m_historyList;
  QPlainTextEdit *m_editor;
  QTabWidget *m_textTabs;
  TypeToolTextPreview *m_preview;
  QComboBox *m_fontFamilyCombo;
  QComboBox *m_fontStyleCombo;
  QComboBox *m_fontSizeCombo;
  QComboBox *m_formatCombo;
  QCheckBox *m_preserveLineBreaks;
  QPushButton *m_saveEntryButton;
  QTimer *m_saveTimer;
  std::function<void(const std::wstring &)> m_textChanged;

  TypeToolFontSettings chosenFont() const {
    TypeToolFontSettings font;
    font.family = m_fontFamilyCombo->currentText().toStdWString();
    font.style  = m_fontStyleCombo->currentText().toStdWString();
    font.size   = m_fontSizeCombo->currentText().toStdWString();
    return font;
  }

  TypeToolTextEntry editorEntry() const {
    TypeToolTextEntry entry;
    entry.source                   = m_editor->toPlainText().toStdWString();
    entry.format                   = m_formatCombo->currentIndex() == 1
                                         ? TypeToolTextFormat::Markdown
                                         : TypeToolTextFormat::PlainText;
    entry.preserveSourceLineBreaks = m_preserveLineBreaks->isChecked();
    entry.font                     = chosenFont();
    return entry;
  }

  void refreshTextPreview() {
    m_preview->setEntry(editorEntry(), m_tool->verticalOrientation());
  }

  void refreshFontControls() {
    TypeToolFontSettings font = m_tool->currentFontSettings();
    QSignalBlocker familyBlocker(m_fontFamilyCombo);
    QSignalBlocker styleBlocker(m_fontStyleCombo);
    QSignalBlocker sizeBlocker(m_fontSizeCombo);

    m_fontFamilyCombo->clear();
    m_fontFamilyCombo->addItems(toQStrings(m_tool->fontFamilies()));
    m_fontFamilyCombo->setCurrentText(toQString(font.family));

    m_fontStyleCombo->clear();
    m_fontStyleCombo->addItems(toQStrings(m_tool->fontStyles()));
    m_fontStyleCombo->setCurrentText(toQString(font.style));

    m_fontSizeCombo->clear();
    m_fontSizeCombo->addItems(toQStrings(m_tool->fontSizes()));
    m_fontSizeCombo->setCurrentText(toQString(font.size));
    refreshTextPreview();
  }

  void applyFontControls(bool familyChanged = false) {
    TypeToolFontSettings font = chosenFont();
    if (familyChanged) font.style.clear();
    m_tool->applyFontSettings(font);
    refreshFontControls();
    scheduleDraftSave();
  }

  void setEditorEntry(const TypeToolTextEntry &entry, bool notify = true) {
    TypeToolTextEntry resolvedEntry  = entry;
    TypeToolFontSettings currentFont = m_tool->currentFontSettings();
    if (resolvedEntry.font.family.empty())
      resolvedEntry.font.family = currentFont.family;
    if (resolvedEntry.font.style.empty())
      resolvedEntry.font.style = currentFont.style;
    if (resolvedEntry.font.size.empty())
      resolvedEntry.font.size = currentFont.size;
    m_tool->applyFontSettings(resolvedEntry.font);

    QSignalBlocker editorBlocker(m_editor);
    QSignalBlocker formatBlocker(m_formatCombo);
    QSignalBlocker lineBreakBlocker(m_preserveLineBreaks);
    m_editor->setPlainText(toQString(resolvedEntry.source));
    m_saveEntryButton->setEnabled(!resolvedEntry.source.empty());
    m_formatCombo->setCurrentIndex(
        resolvedEntry.format == TypeToolTextFormat::Markdown ? 1 : 0);
    m_preserveLineBreaks->setChecked(resolvedEntry.preserveSourceLineBreaks);
    m_preserveLineBreaks->setEnabled(resolvedEntry.format ==
                                     TypeToolTextFormat::Markdown);
    refreshFontControls();
    resolvedEntry.font = m_tool->currentFontSettings();
    m_history.setDraft(resolvedEntry);
    m_textTabs->setCurrentIndex(
        resolvedEntry.format == TypeToolTextFormat::Markdown ? 1 : 0);
    if (notify) {
      m_saveTimer->start();
      if (m_textChanged) m_textChanged(resolvedEntry.source);
    }
  }

  void saveTextDocument() {
    const bool markdown = editorEntry().format == TypeToolTextFormat::Markdown;
    const QString plainFilter    = tr("Plain text (*.txt)");
    const QString markdownFilter = tr("Markdown (*.md *.markdown)");
    QFileDialog dialog(this, tr("Save Text Source"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilters(QStringList() << plainFilter << markdownFilter);
    dialog.selectNameFilter(markdown ? markdownFilter : plainFilter);
    dialog.setDefaultSuffix(markdown ? QStringLiteral("md")
                                     : QStringLiteral("txt"));
    dialog.selectFile(markdown ? QStringLiteral("text.md")
                               : QStringLiteral("text.txt"));
    connect(&dialog, &QFileDialog::filterSelected, &dialog,
            [&dialog, markdownFilter](const QString &filter) {
              dialog.setDefaultSuffix(filter == markdownFilter
                                          ? QStringLiteral("md")
                                          : QStringLiteral("txt"));
            });
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
      return;
    QString error;
    if (!saveTextSource(dialog.selectedFiles().first(), m_editor->toPlainText(),
                        error))
      QMessageBox::warning(this, tr("Save Text Source"),
                           tr("The text could not be saved.\n%1").arg(error));
  }

  void saveCurrentTextToHistory() {
    const TypeToolTextEntry entry = editorEntry();
    if (entry.source.empty()) return;
    m_history.setDraft(entry);
    m_history.addEntry(entry.source);
    m_history.saveDraft();
    rebuildHistoryList();
    QSignalBlocker blocker(m_historyList);
    m_historyList->setCurrentRow(0);
  }

  void saveTextHistory() {
    QFileDialog dialog(this, tr("Save Text History"));
    dialog.setAcceptMode(QFileDialog::AcceptSave);
    dialog.setFileMode(QFileDialog::AnyFile);
    dialog.setNameFilter(tr("Type Tool history (*.json)"));
    dialog.setDefaultSuffix(QStringLiteral("json"));
    dialog.selectFile(QStringLiteral("type-tool-history.json"));
    if (dialog.exec() != QDialog::Accepted || dialog.selectedFiles().isEmpty())
      return;
    QString error;
    const QString json =
        QString::fromUtf8(serializeHistory(m_history.entries()));
    if (!saveTextSource(dialog.selectedFiles().first(), json, error))
      QMessageBox::warning(
          this, tr("Save Text History"),
          tr("The history could not be saved.\n%1").arg(error));
  }

  void loadTextHistory() {
    const QString fileName = QFileDialog::getOpenFileName(
        this, tr("Load Text History"), QString(),
        tr("Type Tool history (*.json);;All files (*)"));
    if (fileName.isEmpty()) return;
    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
      QMessageBox::warning(this, tr("Load Text History"),
                           tr("The history file could not be opened.\n%1")
                               .arg(file.errorString()));
      return;
    }
    std::vector<TypeToolTextEntry> loaded;
    QString error;
    if (!deserializeHistory(file.readAll(), loaded, error)) {
      QMessageBox::warning(this, tr("Load Text History"), error);
      return;
    }
    if (!m_history.entries().empty()) {
      QMessageBox question(this);
      question.setWindowTitle(tr("Load Text History"));
      question.setIcon(QMessageBox::Question);
      question.setText(
          tr("Merge the loaded entries into Recent Text, or replace the saved "
             "listing?"));
      question.setInformativeText(
          tr("Merge puts loaded entries first and keeps up to %1 entries. Your "
             "current text is kept.")
              .arg(cTextHistoryLimit));
      QPushButton *merge =
          question.addButton(tr("Merge"), QMessageBox::AcceptRole);
      QPushButton *replace =
          question.addButton(tr("Replace"), QMessageBox::DestructiveRole);
      question.addButton(QMessageBox::Cancel);
      question.setDefaultButton(merge);
      question.exec();
      if (question.clickedButton() == merge)
        loaded = mergeHistory(loaded, m_history.entries());
      else if (question.clickedButton() != replace)
        return;
    }
    m_history.setEntries(loaded);
    // Loading a listing does not replace the draft or the active canvas text.
    rebuildHistoryList(false);
  }

  void importTextDocument() {
    QString fileName = QFileDialog::getOpenFileName(
        this, tr("Import Text Document"), QString(),
        tr("Text documents (*.txt *.md *.markdown);;Plain text (*.txt);;"
           "Markdown (*.md *.markdown)"));
    if (fileName.isEmpty()) return;

    QFileInfo fileInfo(fileName);
    if (fileInfo.size() > cTextImportWarningSize &&
        QMessageBox::question(
            this, tr("Import Large Text Document"),
            tr("This file is larger than 1 MB and may be slow to convert to "
               "Type Tool geometry. Import it anyway?")) != QMessageBox::Yes)
      return;

    QFile file(fileName);
    if (!file.open(QIODevice::ReadOnly)) {
      QMessageBox::warning(this, tr("Import Text Document"),
                           tr("The selected file could not be opened."));
      return;
    }

    QByteArray bytes = file.readAll();
    QTextCodec::ConverterState state;
    QString source = QTextCodec::codecForName("UTF-8")->toUnicode(
        bytes.constData(), bytes.size(), &state);
    if (state.invalidChars > 0 &&
        QMessageBox::question(
            this, tr("Invalid UTF-8 Text"),
            tr("The file contains invalid UTF-8 data. Invalid characters "
               "will be replaced. Continue?")) != QMessageBox::Yes)
      return;

    if (!source.isEmpty() && source.at(0) == QChar::ByteOrderMark)
      source.remove(0, 1);

    TypeToolTextEntry entry;
    entry.source   = normalizedText(source.toStdWString());
    QString suffix = fileInfo.suffix().toLower();
    entry.format =
        suffix == QStringLiteral("md") || suffix == QStringLiteral("markdown")
            ? TypeToolTextFormat::Markdown
            : TypeToolTextFormat::PlainText;
    entry.preserveSourceLineBreaks = true;
    setEditorEntry(entry);
    if (entry.format == TypeToolTextFormat::PlainText) m_editor->setFocus();
  }

  void rebuildHistoryList(bool restoreSelection = true) {
    int oldRow = m_historyList->currentRow();
    QSignalBlocker blocker(m_historyList);
    m_historyList->clear();
    for (const TypeToolTextEntry &entry : m_history.entries()) {
      QString label = toQString(entry.source);
      label.replace('\n', QChar(0x21B5));
      if (label.size() > 80) label = label.left(77) + QStringLiteral("...");
      if (entry.format == TypeToolTextFormat::Markdown)
        label.prepend(QStringLiteral("[MD] "));
      QString fontLabel =
          QStringLiteral("%1, %2, %3")
              .arg(toQString(entry.font.family), toQString(entry.font.style),
                   toQString(entry.font.size));
      if (!entry.font.family.empty())
        label.prepend(QStringLiteral("[%1] ").arg(fontLabel));
      QListWidgetItem *item = new QListWidgetItem(label, m_historyList);
      QString toolTip       = toQString(entry.source);
      if (!entry.font.family.empty())
        toolTip += QStringLiteral("\n\n%1: %2\n%3: %4\n%5: %6")
                       .arg(tr("Font"), toQString(entry.font.family),
                            tr("Style"), toQString(entry.font.style),
                            tr("Size"), toQString(entry.font.size));
      item->setToolTip(toolTip);
    }
    if (restoreSelection && oldRow >= 0 && oldRow < m_historyList->count())
      m_historyList->setCurrentRow(oldRow);
  }

  void scheduleDraftSave() {
    const TypeToolTextEntry entry = editorEntry();
    m_history.setDraft(entry);
    refreshTextPreview();
    m_saveTimer->start();
    if (m_textChanged) m_textChanged(entry.source);
  }

public:
  TypeToolTextHistoryPopup(
      QWidget *parent, TypeTool *tool, TypeToolTextHistory &history,
      std::function<void(const std::wstring &)> textChanged)
      : DVGui::Dialog(parent, false, false, QStringLiteral("TypeToolHistory"))
      , m_tool(tool)
      , m_history(history)
      , m_historyList(new QListWidget(this))
      , m_editor(new QPlainTextEdit(this))
      , m_textTabs(new QTabWidget(this))
      , m_preview(new TypeToolTextPreview(this))
      , m_fontFamilyCombo(new QComboBox(this))
      , m_fontStyleCombo(new QComboBox(this))
      , m_fontSizeCombo(new QComboBox(this))
      , m_formatCombo(new QComboBox(this))
      , m_preserveLineBreaks(
            new QCheckBox(tr("Preserve source line breaks for Markdown"), this))
      , m_saveEntryButton(new QPushButton(tr("Save to History"), this))
      , m_saveTimer(new QTimer(this))
      , m_textChanged(std::move(textChanged)) {
    setWindowTitle(tr("Type Tool Text History"));
    setMinimumSize(520, 460);

    m_historyList->setAlternatingRowColors(true);
    m_historyList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_historyList->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_historyList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_editor->setPlaceholderText(tr("Enter text to place with the Type Tool."));
    m_fontSizeCombo->setEditable(true);
    m_fontSizeCombo->lineEdit()->setValidator(
        new QIntValidator(1, 1000, m_fontSizeCombo));
    m_formatCombo->addItem(tr("Plain Text"));
    m_formatCombo->addItem(tr("Markdown"));
    QScrollArea *previewArea = new QScrollArea(this);
    previewArea->setWidget(m_preview);
    previewArea->setWidgetResizable(false);
    m_textTabs->addTab(m_editor, tr("Source"));
    m_textTabs->addTab(previewArea, tr("Preview"));
    setEditorEntry(m_history.draft(), false);

    QVBoxLayout *layout = new QVBoxLayout;
    layout->addWidget(new QLabel(tr("Editable Text"), this));
    layout->addWidget(m_textTabs, 2);

    QHBoxLayout *fontLayout = new QHBoxLayout;
    fontLayout->addWidget(new QLabel(tr("Font:"), this));
    fontLayout->addWidget(m_fontFamilyCombo, 2);
    fontLayout->addWidget(new QLabel(tr("Style:"), this));
    fontLayout->addWidget(m_fontStyleCombo, 1);
    fontLayout->addWidget(new QLabel(tr("Size:"), this));
    fontLayout->addWidget(m_fontSizeCombo);
    layout->addLayout(fontLayout);

    QHBoxLayout *formatLayout = new QHBoxLayout;
    formatLayout->addWidget(new QLabel(tr("Document Format:"), this));
    formatLayout->addWidget(m_formatCombo);
    formatLayout->addWidget(m_preserveLineBreaks);
    formatLayout->addStretch(1);
    layout->addLayout(formatLayout);
    QLabel *markdownNote =
        new QLabel(tr("Markdown is formatted in Preview and on the canvas. "
                      "Images are not embedded."),
                   this);
    markdownNote->setWordWrap(true);
    layout->addWidget(markdownNote);
    layout->addWidget(
        new QLabel(tr("Recent Text (last %1)").arg(cTextHistoryLimit), this));
    layout->addWidget(m_historyList, 1);

    QPushButton *importButton   = new QPushButton(tr("Import Text..."), this);
    QPushButton *saveTextButton = new QPushButton(tr("Save Text..."), this);
    QPushButton *deleteButton   = new QPushButton(tr("Delete Entry"), this);
    QPushButton *clearButton    = new QPushButton(tr("Clear History"), this);
    QPushButton *closeButton    = new QPushButton(tr("Close"), this);
    QPushButton *loadHistoryButton =
        new QPushButton(tr("Load History..."), this);
    QPushButton *saveHistoryButton =
        new QPushButton(tr("Save History..."), this);
    QHBoxLayout *buttonLayout = new QHBoxLayout;
    buttonLayout->addWidget(importButton);
    buttonLayout->addWidget(saveTextButton);
    buttonLayout->addWidget(m_saveEntryButton);
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(closeButton);
    layout->addLayout(buttonLayout);
    QHBoxLayout *historyButtons = new QHBoxLayout;
    historyButtons->addWidget(loadHistoryButton);
    historyButtons->addWidget(saveHistoryButton);
    historyButtons->addWidget(deleteButton);
    historyButtons->addWidget(clearButton);
    historyButtons->addStretch(1);
    layout->addLayout(historyButtons);
    addLayout(layout);

    m_saveTimer->setSingleShot(true);
    m_saveTimer->setInterval(300);

    connect(m_saveTimer, &QTimer::timeout, this,
            [this]() { m_history.saveDraft(); });
    connect(m_editor, &QPlainTextEdit::textChanged, this, [this]() {
      m_saveEntryButton->setEnabled(!m_editor->toPlainText().isEmpty());
      scheduleDraftSave();
    });
    connect(
        m_formatCombo,
        static_cast<void (QComboBox::*)(int)>(&QComboBox::currentIndexChanged),
        this, [this](int index) {
          m_preserveLineBreaks->setEnabled(index == 1);
          scheduleDraftSave();
        });
    connect(m_preserveLineBreaks, &QCheckBox::toggled, this,
            [this]() { scheduleDraftSave(); });
    connect(m_fontFamilyCombo,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this,
            [this](int) { applyFontControls(true); });
    connect(m_fontStyleCombo,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this,
            [this](int) { applyFontControls(); });
    connect(m_fontSizeCombo,
            static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this,
            [this](int) { applyFontControls(); });
    connect(m_fontSizeCombo->lineEdit(), &QLineEdit::editingFinished, this,
            [this]() { applyFontControls(); });
    connect(m_historyList, &QListWidget::currentRowChanged, this,
            [this](int row) {
              if (row < 0 || row >= (int)m_history.entries().size()) return;
              setEditorEntry(m_history.entries()[row]);
            });
    connect(importButton, &QPushButton::clicked, this,
            [this]() { importTextDocument(); });
    connect(saveTextButton, &QPushButton::clicked, this,
            [this]() { saveTextDocument(); });
    connect(m_saveEntryButton, &QPushButton::clicked, this,
            [this]() { saveCurrentTextToHistory(); });
    connect(loadHistoryButton, &QPushButton::clicked, this,
            [this]() { loadTextHistory(); });
    connect(saveHistoryButton, &QPushButton::clicked, this,
            [this]() { saveTextHistory(); });
    connect(deleteButton, &QPushButton::clicked, this, [this]() {
      int row = m_historyList->currentRow();
      if (row < 0) return;
      m_history.removeEntry(row);
      rebuildHistoryList(false);
    });
    connect(clearButton, &QPushButton::clicked, this, [this]() {
      if (QMessageBox::question(
              this, tr("Clear Text History"),
              tr("Remove all saved Type Tool text entries?")) !=
          QMessageBox::Yes)
        return;
      m_history.clear();
      rebuildHistoryList(false);
    });
    connect(closeButton, &QPushButton::clicked, this, &QWidget::hide);
    connect(this, &DVGui::Dialog::dialogClosed, this, [this]() {
      m_saveTimer->stop();
      m_history.setDraft(editorEntry());
      m_history.saveDraft();
    });

    rebuildHistoryList();
  }

  void setEditorText(const std::wstring &text) {
    const QString normalized = toQString(normalizedText(text));
    if (m_editor->toPlainText() == normalized) return;
    QSignalBlocker blocker(m_editor);
    m_editor->setPlainText(normalized);
    m_saveEntryButton->setEnabled(!normalized.isEmpty());
    m_history.setDraftSource(text);
    refreshTextPreview();
    m_saveTimer->start();
  }

  void syncFontControls() {
    refreshFontControls();
    m_history.setDraftFont(m_tool->currentFontSettings());
    m_saveTimer->start();
  }

  void refreshHistory() { rebuildHistoryList(); }

  void showAndRaise() {
    refreshHistory();
    show();
    raise();
    activateWindow();
  }
};

//---------------------------------------------------------

class Window final : public TypeToolWindow {
  TypeTool &m_tool;
  // Its parent's, which may go away with it.
  QPointer<TypeToolTextHistoryPopup> m_popup;

public:
  explicit Window(TypeTool &tool) : m_tool(tool) {}

  void show() override {
    if (!m_popup)
      m_popup = new TypeToolTextHistoryPopup(QApplication::activeWindow(),
                                             &m_tool, m_tool.textHistory(),
                                             [this](const std::wstring &text) {
                                               m_tool.setTextFromHistory(text);
                                             });
    m_popup->showAndRaise();
  }
  void hide() override {
    if (m_popup) m_popup->hide();
  }
  bool isThere() const override { return m_popup; }

  void setText(const std::wstring &text) override {
    m_popup->setEditorText(text);
  }
  void fontChanged() override { m_popup->syncFontControls(); }
  void entriesChanged() override { m_popup->refreshHistory(); }
};

}  // namespace

std::unique_ptr<TypeToolWindow> newTypeToolWindow(TypeTool &tool) {
  return std::unique_ptr<TypeToolWindow>(new Window(tool));
}
