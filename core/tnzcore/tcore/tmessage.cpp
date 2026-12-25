// Messages from the core to the user (tmessage.h, step 13c of
// doc/nexttoonz_core_noqt.md): the sink the program sets, or standard error.

#include "tmessage.h"

#include <atomic>
#include <cstdio>

std::string messagePlainText(const TMessage &message) {
  const std::string &src = message.text.source;
  std::string out;
  out.reserve(src.size());
  for (size_t i = 0; i < src.size(); ++i) {
    if (src[i] == '%' && i + 1 < src.size() && src[i + 1] >= '1' &&
        src[i + 1] <= '9') {
      size_t n = size_t(src[i + 1] - '1');
      if (n < message.args.size()) {
        out += message.args[n].source;
        ++i;
        continue;
      }
    }
    out += src[i];
  }
  return out;
}

namespace {

void toStandardError(const TMessage &message) {
  static const char *const names[] = {"Info", "Warning", "Error"};
  std::fprintf(stderr, "%s: %s\n", names[message.level],
               messagePlainText(message).c_str());
}

std::atomic<TMessageSink> currentSink{nullptr};

}  // namespace

TMessageSink setMessageSink(TMessageSink sink) {
  TMessageSink previous = currentSink.exchange(sink);
  return previous ? previous : &toStandardError;
}

void reportMessage(const TMessage &message) {
  TMessageSink sink = currentSink.load();
  (sink ? sink : &toStandardError)(message);
}

//------------------------------------------------------------------------------

namespace {
std::atomic<TBusySink> busySink{nullptr};
std::atomic<TProgressSink> progressSink{nullptr};
}  // namespace

TBusySink setBusySink(TBusySink sink) { return busySink.exchange(sink); }

TBusyScope::TBusyScope() {
  if (TBusySink sink = busySink.load()) sink(true);
}

TBusyScope::~TBusyScope() {
  if (TBusySink sink = busySink.load()) sink(false);
}

TProgressSink setProgressSink(TProgressSink sink) {
  return progressSink.exchange(sink);
}

void reportProgress(const TProgressEvent &event) {
  if (TProgressSink sink = progressSink.load()) sink(event);
}
