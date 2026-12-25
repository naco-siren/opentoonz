#pragma once

#ifndef TCONVERT_INCLUDED
#define TCONVERT_INCLUDED

#include "tcommon.h"

#include <string>
#include <vector>
class TFilePath;

//
// Nota: il file tconvert.cpp esiste gia' in rop.
// l'implementazione di queste funzioni si trova in tstring.cpp
//

#undef DVAPI
#ifdef TNZCORE_EXPORTS  // TNZCORE_DLL
#define DVAPI DV_EXPORT_API
#else
#define DVAPI DV_IMPORT_API
#endif

DVAPI bool isInt(std::string s);
DVAPI bool isDouble(std::string s);

DVAPI std::string to_string(double v, int prec);
DVAPI std::string to_string(std::wstring s);
DVAPI std::string to_string(const TFilePath &fp);
DVAPI std::string to_string(void *p);
//! A double as text that tells it apart from every other double: 17
//! significant digits, in the classic locale, -0 written as 0. Aliases, which
//! results are shared by, write their numbers with it (known issues 149, 150).
DVAPI std::string to_exact_string(double v);

DVAPI bool isInt(std::wstring s);
DVAPI bool isDouble(std::wstring s);

DVAPI std::wstring to_wstring(std::string s);

// What QString (Qt 5) did, for the code that used to go through it
// (doc/nexttoonz_core_noqt.md, migration step 4):
//   toLowerAsQString(s)      QString::toLower: full Unicode lowercase
//   roundTripAsQString(s)    QString::fromStdWString(s).toStdWString(): a
//                            leading byte order mark dropped, surrogates that
//                            are not half of a pair become U+FFFD...
//   isValidAsQString(s)      whether QString::fromStdWString(s) is valid
//                            UTF-16 (QRegularExpression matches nothing in a
//                            string that is not)
//   toUtf8AsQString(s)       QString::fromStdWString(s).toStdString() for a
//                            string roundTripAsQString leaves unchanged
//   equalsIgnoringCaseAsQString(a, b)
//                            QString::compare(a, b, Qt::CaseInsensitive) == 0
//                            for strings roundTripAsQString leaves unchanged
DVAPI std::wstring toLowerAsQString(const std::wstring &s);
DVAPI std::wstring roundTripAsQString(const std::wstring &s);
DVAPI bool isValidAsQString(const std::wstring &s);
DVAPI std::string toUtf8AsQString(const std::wstring &s);
DVAPI bool equalsIgnoringCaseAsQString(const std::wstring &a,
                                       const std::wstring &b);

//   argAsQString(s, a)       QString::fromStdWString(s).arg(
//                            QString::fromStdWString(a)).toStdWString()
//                            (Qt 5.15): every occurrence of the lowest
//                            placeholder %n (n of one or two digits, %Ln as
//                            well) replaced by a; s unchanged when it has
//                            none. Only the ASCII digits count as digits
//                            (Qt took any Unicode decimal digit) (step 17e)
DVAPI std::wstring argAsQString(const std::wstring &s, const std::wstring &a);

//   toUtf16AsQString(s)      the UTF-16 code units of
//                            QString::fromStdWString(s), for code that
//                            counted and cut them (size(), left(), indexOf())
//   fromUtf16AsQString(u)    QString(u).toStdWString(): on Linux and macOS a
//                            surrogate that is not half of a pair becomes
//                            U+FFFD (step 18c)
DVAPI std::u16string toUtf16AsQString(const std::wstring &s);
DVAPI std::wstring fromUtf16AsQString(const std::u16string &units);

//   fromShiftJisAsQString(b)  QTextCodec::codecForName("SJIS")->toUnicode(b)
//                            (Qt 5.15): JIS X 0208 through CP932 (iconv; on
//                            Windows the system's), not CP932's NEC and IBM
//                            extensions, U+FFFD for what it cannot decode, a
//                            lead byte at the end dropped. For the names of
//                            psd layers (step 17e; the other way round from
//                            decision Q14-C's encoding in the image library)
DVAPI std::wstring fromShiftJisAsQString(const std::string &bytes);

//   fromShiftJis(b)          the names of psd layers: through the codec the
//                            program set, else fromShiftJisAsQString(b)
DVAPI std::wstring fromShiftJis(const std::string &bytes);

// The codec of the psd layers' names (step 20e). The desktop sets
// QTextCodec's "SJIS", which is Qt's own on macOS and Windows and ICU's on
// Linux (known issue 85). Not owned. setShiftJisCodec() returns the one it
// replaces; nullptr, the core's own.
struct TShiftJisCodec {
  std::wstring (*decode)(const std::string &bytes);
  std::string (*encode)(const std::string &utf8);
};
DVAPI const TShiftJisCodec *setShiftJisCodec(const TShiftJisCodec *codec);
DVAPI const TShiftJisCodec *shiftJisCodec();

// Numbers and wildcards as Qt 5.15 wrote and read them (step 8a):
//   toStringAsQString(v)          QString::number(v, 'g', 17), in UTF-8
//   toFixedAsQTextStream(v, n)    see below
//   toDoubleAsQString(s, ok)      QString::fromStdString(s).toDouble(ok)
//   toIntAsQString(s, ok)         QString::fromStdString(s).toInt(ok)
//   matchesWildcardsAsQDir(f, n)  QDir::match(f, n)
DVAPI std::string toStringAsQString(double v);
//   toStringAsQString(v, p)       QString::number(v, 'g', p), in UTF-8; p 6
//                                 is QString::number(v) (step 17e)
DVAPI std::string toStringAsQString(double v, int precision);
//   toFixedAsQTextStream(v, n)   what a QTextStream with FixedNotation and
//                                realNumberPrecision n writes for v (step
//                                14c: the svg writer's coordinates)
DVAPI std::string toFixedAsQTextStream(double v, int precision);
DVAPI double toDoubleAsQString(const std::string &s, bool *ok = nullptr);
DVAPI int toIntAsQString(const std::string &s, bool *ok = nullptr);
DVAPI bool matchesWildcardsAsQDir(const std::vector<std::wstring> &filters,
                                  const std::wstring &name);

inline bool fromStr(int &v, std::string s) {
  if (isInt(s)) {
    v = std::stoi(s);
    return true;
  } else
    return false;
}

inline bool fromStr(double &v, std::string s) {
  if (isDouble(s)) {
    v = std::stod(s);
    return true;
  } else
    return false;
}

inline bool fromStr(std::string &out, std::string s) {
  out = s;
  return true;
}

DVAPI std::string toUpper(std::string a);
DVAPI std::string toLower(std::string a);

DVAPI std::wstring toUpper(std::wstring a);
DVAPI std::wstring toLower(std::wstring a);

#ifdef NEXTTOONZ_QT_INTEROP
// Conveniences for the code on the Qt side; the target nexttoonz_qt_interop
// turns them on (doc/nexttoonz_core_noqt.md, section 6). The core libraries
// themselves must not use them.
#include <QString>

inline bool fromStr(int &v, QString s) {
  bool ret;
  v = s.toInt(&ret);
  return ret;
}

inline bool fromStr(double &v, QString s) {
  bool ret;
  v = s.toDouble(&ret);
  return ret;
}

#endif

#endif
