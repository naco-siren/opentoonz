#pragma once

#ifndef TXSHZERARYFXLEVEL_INCLUDED
#define TXSHZERARYFXLEVEL_INCLUDED

#include "toonz/txshlevel.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================
// forward declarations
class TXsheet;
class TXshZeraryFxColumn;

//=============================================================================
//! The TXshZeraryFxLevel class provides a zerary fx level of xsheet and allows
//! its management.
/*!Inherits \b TXshLevel.
 */
//=============================================================================

class DVAPI TXshZeraryFxLevel final : public TXshLevel {
  PERSIST_DECLARATION(TXshZeraryFxLevel)

  TXshZeraryFxColumn *m_zeraryFxColumn;
  bool m_ownsColumn;  //!< Whether m_zeraryFxColumn is referenced (see below).

  DECLARE_CLASS_CODE
public:
  TXshZeraryFxLevel();
  ~TXshZeraryFxLevel();

  /*!
Return the \b TXshZeraryFxLevel zerary fx level.
*/
  TXshZeraryFxLevel *getZeraryFxLevel() override { return this; }

  //! The column whose own level this is: it holds this level, so the level
  //! points back at it without a reference (they held one on each other,
  //! and neither was ever freed: known issue 22); the column sets it to
  //! null when it dies.
  void setOwnColumn(TXshZeraryFxColumn *column);
  //! A level made to carry a zerary fx in copied cells holds its column
  //! (TCellDataCore::cloneZeraryFx()).
  void setColumn(TXshZeraryFxColumn *column);
  //! Null once the column whose own level this is has died.
  TXshZeraryFxColumn *getColumn() const { return m_zeraryFxColumn; }

  void loadData(TIStream &is) override;
  void saveData(TOStream &os) override;

  void load() override;
  void save() override;

private:
  // not implemented
  TXshZeraryFxLevel(const TXshZeraryFxLevel &);
  TXshZeraryFxLevel &operator=(const TXshZeraryFxLevel &);
};

typedef TSmartPointerT<TXshZeraryFxLevel> TXshZeraryFxLevelP;

#endif
