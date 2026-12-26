#pragma once

#ifndef XSHEET_CMDS_ENV_H
#define XSHEET_CMDS_ENV_H

// A scene with a sheet, two levels, a and b, and the handles and the context
// that the commands on the sheet work on.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "tconvert.h"
#include "tundo.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/tproject.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/txsheet.h"
#include "toonz/txsheetcmdcontext.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/txshcell.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include <string>

class XsheetCmds : public ::testing::Test {
protected:
  void SetUp() override {
    TUndoManager::manager()->setUndoMemorySize(20);
    ToonzScene *scene = new ToonzScene();
    TProjectManager::instance()->initializeScene(scene);
    m_sceneHandle.setScene(scene);
    m_xsh = scene->getXsheet();
    m_xsheetHandle.setXsheet(m_xsh);
    m_a = level(L"a");
    m_b = level(L"b");

    m_ctx.xsheet = &m_xsheetHandle;
    m_ctx.scene  = &m_sceneHandle;
    m_ctx.object = &m_objectHandle;
    m_ctx.fx     = &m_fxHandle;
    m_ctx.column = &m_columnHandle;
    m_ctx.frame  = &m_frameHandle;

    m_xsheetHandle.addListener([this](TXsheetHandleCore::Event e, int) {
      if (e == TXsheetHandleCore::Event::XsheetChanged) m_changes++;
    });
  }

  void TearDown() override {
    TUndoManager::manager()->reset();
    m_fxHandle.setFx(nullptr);
    m_xsheetHandle.setXsheet(nullptr);
    m_sceneHandle.setScene(nullptr);
  }

  ToonzScene *scene() const { return m_sceneHandle.getScene(); }

  TXshSimpleLevel *level(const std::wstring &name) {
    return scene()->createNewLevel(PLI_XSHLEVEL, name)->getSimpleLevel();
  }

  static TXshCell cell(TXshLevel *level, int frame) {
    return TXshCell(level, TFrameId(frame));
  }

  // "a1 a1 - b2": the column's cells from row 0; "-" is an empty one
  void put(int col, const std::string &text) {
    int r = 0;
    for (size_t i = 0; i < text.size(); ++r) {
      size_t end = text.find(' ', i);
      if (end == std::string::npos) end = text.size();
      const std::string word = text.substr(i, end - i);
      if (word != "-")
        m_xsh->setCell(
            r, col,
            cell(word[0] == 'a' ? m_a : m_b, std::stoi(word.substr(1))));
      i = end + 1;
    }
  }

  std::string cells(int col) const {
    std::string s;
    int r0, r1;
    if (!m_xsh->getCellRange(col, r0, r1)) return s;
    for (int r = 0; r <= r1; ++r) {
      TXshCell c = m_xsh->getCell(r, col);
      if (r) s += ' ';
      s += c.isEmpty() ? std::string("-")
                       : ::to_string(c.m_level->getName()) +
                             std::to_string(c.m_frameId.getNumber());
    }
    return s;
  }

  static std::string history() {
    TUndoManager *um = TUndoManager::manager();
    const int i      = um->getCurrentHistoryIndex();
    return i ? ::to_string(um->getUndoItem(i)->getHistoryString()) : "";
  }

  static void undo() { EXPECT_TRUE(TUndoManager::manager()->undo()); }
  static void redo() { EXPECT_TRUE(TUndoManager::manager()->redo()); }

  TSceneHandleCore m_sceneHandle;
  TXsheetHandleCore m_xsheetHandle;
  TObjectHandleCore m_objectHandle;
  TFxHandleCore m_fxHandle;
  TColumnHandleCore m_columnHandle;
  TFrameHandleCore m_frameHandle;
  TXsheetCmdContext m_ctx;
  TXsheet *m_xsh       = nullptr;
  TXshSimpleLevel *m_a = nullptr;
  TXshSimpleLevel *m_b = nullptr;
  int m_changes        = 0;
};

#endif  // XSHEET_CMDS_ENV_H
