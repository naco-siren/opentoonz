// The interface's busy and progress sinks for the core (corefeedback.h, step
// 17c of doc/nexttoonz_core_noqt.md): what the core did itself before.

#include "toonzqt/corefeedback.h"

#include "tmessage.h"

#include <QApplication>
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

}  // namespace

void installCoreFeedbackSinks() {
  setBusySink(&showBusy);
  setProgressSink(&showProgress);
}
