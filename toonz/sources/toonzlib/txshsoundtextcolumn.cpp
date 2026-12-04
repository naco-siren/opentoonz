

#include "toonz/txshsoundtextcolumn.h"
#include "tconvert.h"
#include "toonz/txshsoundtextlevel.h"
#include "toonz/txshleveltypes.h"
#include "tstream.h"

//=============================================================================

TXshSoundTextColumn::TXshSoundTextColumn() {}

TXshSoundTextColumn::~TXshSoundTextColumn() {}

TXshColumn::ColumnType TXshSoundTextColumn::getColumnType() const {
  return eSoundTextType;
}

//-----------------------------------------------------------------------------

void TXshSoundTextColumn::createSoundTextLevel(
    int row, const std::vector<std::wstring> &textList) {
  if (textList.empty()) return;

  // Level managed by smart pointer; refcount handled via TXshCell
  TSmartPointerT<TXshSoundTextLevel> level = new TXshSoundTextLevel();
  level->setType(SND_TXT_XSHLEVEL);

  TXshCell cell;

  for (int i = 0; i < (int)textList.size(); i++, row++) {
    std::wstring str = textList.at(i);

    // "<none>": reuse previous cell, except for first entry
    if (str == L"<none>") {
      if (i > 0) {
        setCell(row, cell);
        continue;
      }
      str = L"";
    }

    level->setFrameTextW(i, str);

    TFrameId fid(i + 1);
    cell = TXshCell(level.getPointer(), fid);

    setCell(row, cell);
  }
}

//-----------------------------------------------------------------------------

bool TXshSoundTextColumn::canSetCell(const TXshCell &cell) const {
  return cell.isEmpty() || cell.m_level->getSoundTextLevel() != 0;
}

//-----------------------------------------------------------------------------

TXshColumn *TXshSoundTextColumn::clone() const {
  TXshSoundTextColumn *column = new TXshSoundTextColumn();
  column->setXsheet(getXsheet());
  column->setStatusWord(getStatusWord());
  column->m_cells = m_cells;
  column->m_first = m_first;
  return column;
}

//-----------------------------------------------------------------------------

void TXshSoundTextColumn::loadData(TIStream &is) {
  std::string tagName;

  while (is.openChild(tagName)) {
    if (tagName == "cells") {
      while (is.openChild(tagName)) {
        if (tagName == "cell") {
          TPersist *p             = 0;
          std::string rowRangeStr = "1";
          int fidNumber           = 1;
          TFilePath path;

          is >> rowRangeStr >> fidNumber >> p;

          TXshLevel *xshLevel = dynamic_cast<TXshLevel *>(p);
          TXshCell cell(xshLevel, TFrameId(fidNumber));

          // QString::split('-') and toInt() (0 for what is no number)
          std::vector<std::string> rows(1);
          for (char c : rowRangeStr)
            if (c == '-')
              rows.emplace_back();
            else
              rows.back() += c;

          if (rows.size() == 1) {
            setCell(toIntAsQString(rows[0]), cell);
          } else if (rows.size() == 2) {
            for (int r = toIntAsQString(rows[0]); r <= toIntAsQString(rows[1]);
                 r++)
              setCell(r, cell);
          }
        } else {
          throw TException("TXshLevelColumn, unknown tag(2): " + tagName);
        }
        is.closeChild();
      }
    } else if (!loadCellMarks(tagName, is)) {
      throw TException("TXshLevelColumn, unknown tag: " + tagName);
    }
    is.closeChild();
  }
}

//-----------------------------------------------------------------------------

void TXshSoundTextColumn::saveData(TOStream &os) {
  int r0, r1;

  if (getRange(r0, r1)) {
    os.openChild("cells");

    TXshCell prevCell;
    int fromR = r0;

    for (int r = r0; r <= r1; r++) {
      TXshCell cell = getCell(r);

      // New run of identical cells
      if (cell != prevCell) {
        if (!prevCell.isEmpty()) {
          int toR      = r - 1;
          TFrameId fid = prevCell.m_frameId;

          if (fromR == toR) {
            os.child("cell")
                << toR << fid.getNumber() << prevCell.m_level.getPointer();
          } else {
            std::string rangeStr =
                std::to_string(fromR) + "-" + std::to_string(toR);
            os.child("cell") << rangeStr << fid.getNumber()
                             << prevCell.m_level.getPointer();
          }
        }

        prevCell = cell;
        fromR    = r;
      }

      if (r == r1 && !cell.isEmpty()) {
        int toR      = r;
        TFrameId fid = cell.m_frameId;

        if (fromR == toR) {
          os.child("cell") << toR << fid.getNumber()
                           << cell.m_level.getPointer();
        } else {
          std::string rangeStr =
              std::to_string(fromR) + "-" + std::to_string(toR);
          os.child("cell") << rangeStr << fid.getNumber()
                           << cell.m_level.getPointer();
        }
      }
    }

    os.closeChild();
  }

  saveCellMarks(os);
}

PERSIST_IDENTIFIER(TXshSoundTextColumn, "soundTextColumn")