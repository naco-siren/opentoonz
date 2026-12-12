// The interface's busy and progress sinks for the core (corefeedback.h, step
// 17c of doc/nexttoonz_core_noqt.md): what the core did itself before.

#include "toonzqt/corefeedback.h"

#include "tmessage.h"

#include <QApplication>
#include <QMessageBox>
#include <QCoreApplication>
#include <QPointer>
#include <QProgressDialog>

namespace {

void showBusy(bool busy) {
  if (busy)
    QApplication::setOverrideCursor(Qt::WaitCursor);
  else
    QApplication::restoreOverrideCursor();
}

QString textOf(const TTranslatableText &t) {
  return t.translate ? QCoreApplication::translate(t.context.c_str(),
                                                   t.source.c_str())
                     : QString::fromStdString(t.source);
}

QPointer<QProgressDialog> progressDialog;

// As ToonzScene::loadResources() set its dialog up: modal, no cancel button,
// reset and closed (and deleted) when the value reaches the maximum.
void showProgress(const TProgressEvent &e) {
  switch (e.kind) {
  case TProgressEvent::Begin:
    if (progressDialog) progressDialog->close();
    progressDialog = new QProgressDialog(textOf(e.label), "", 0, e.maximum);
    progressDialog->setModal(true);
    progressDialog->setAutoReset(true);
    progressDialog->setAutoClose(true);
    progressDialog->setAttribute(Qt::WA_DeleteOnClose, true);
    progressDialog->setCancelButton(0);
    progressDialog->setValue(0);
    progressDialog->show();
    break;
  case TProgressEvent::Value:
    if (progressDialog) progressDialog->setValue(e.value);
    break;
  case TProgressEvent::End:
    // closed already when the value reached the maximum
    if (progressDialog) progressDialog->close();
    break;
  }
}

TMessageSink messagesWithoutTitle = nullptr;

// A message that used to have a box of its own (TMessage::title): that box,
// as the core showed it until step 17c, QMessageBox::warning(nullptr, title,
// text) with the text built as the sinks build it (translated, then .arg()
// for each argument). The others go to the sink set before.
void showMessage(const TMessage &message) {
  if (message.title.empty()) {
    if (messagesWithoutTitle) messagesWithoutTitle(message);
    return;
  }
  QString text = textOf(message.text);
  for (const TTranslatableText &arg : message.args) text = text.arg(textOf(arg));
  QMessageBox::warning(nullptr, QString::fromStdString(message.title), text);
}

}  // namespace

void installCoreFeedbackSinks() {
  setBusySink(&showBusy);
  setProgressSink(&showProgress);
  // after TMsgCore::installAsMessageSink(): the messages without a title
  // still go there
  messagesWithoutTitle = setMessageSink(&showMessage);
}
