#pragma once

#ifndef QTSERVICES_H
#define QTSERVICES_H

// Inside tnzqt, and for its tests: the functions behind the services that
// TnzQt::installServices() (installservices.cpp) sets on the core.

#include "traster.h"
#include "tsound.h"
#include "tsystem.h"

#include <memory>
#include <string>
#include <vector>

class TFilePath;
class TKeyValueStore;
class TSoundScrubPlayer;
struct TTranslatableText;
namespace TTextService {
class Service;
}
namespace TTextOutlines {
class Service;
}

std::unique_ptr<TKeyValueStore> openQSettingsStore(const TFilePath &path);
std::wstring translateWithQt(const TTranslatableText &text);
void initThreadQt();
std::wstring formatHistoryDateWithQt(long long msecs);
std::wstring fromShiftJisWithQt(const std::string &bytes);
std::string toShiftJisWithQt(const std::string &utf8);
int compareLettersWithQt(const std::wstring &a, const std::wstring &b);
bool showDocumentWithQt(const TFilePath &path);
std::vector<std::wstring> standardLocationsWithQt(
    TSystem::StandardLocation which, bool writable);
void moveFileToRecycleBinWithQt(const TFilePath &fp);  // Linux only
TTextService::Service *textServiceWithQt();
TTextOutlines::Service *textOutlinesWithQt();
std::wstring defaultFontWithQt();
bool levelFormatMatchesWithQt(const std::wstring &pattern,
                              const std::wstring &path);
TSoundTrackFormat nearestQtDeviceFormat(const TSoundTrackFormat &format);
std::unique_ptr<TSoundScrubPlayer> newQtScrubPlayer();

#endif
