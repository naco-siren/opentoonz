#pragma once

#ifndef TFONT_H
#define TFONT_H

#include "texception.h"

#include <QString>

#include <string>
#include <vector>

#undef DVAPI
#undef DVVAR
#ifdef TNZQT_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//-----------------------------------------------------------------------------

class TFontCreationError final : public TException {
public:
  TFontCreationError() : TException("E_CanNotUseSelectedFont") {}
};

//-----------------------------------------------------------------------------

class TFontLibraryLoadingError final : public TException {
public:
  TFontLibraryLoadingError() : TException("E_CanNotLoadFonts") {}
};

//-----------------------------------------------------------------------------

//! The fonts of the interface: their families and typefaces. (The letters of
//! the type tool are TTextOutlines's.)
class DVAPI TFontManager {
  struct Impl;
  Impl *m_pimpl;

  TFontManager();
  ~TFontManager();

public:
  static TFontManager *instance();

  //! throws TFontLibraryLoadingError if can not load fonts
  void loadFontNames();

  //! The family that getAllTypefaces() is about. Throws TFontCreationError if
  //! there is none of that name, and leaves the old one.
  void setFamily(const std::wstring family);
  void getAllTypefaces(std::vector<std::wstring> &typefaces) const;

  bool isBold(const QString &family, const QString &style);
  bool isItalic(const QString &family, const QString &style);
};

//-----------------------------------------------------------------------------

#endif
