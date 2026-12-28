// The undo manager without Qt (step 16b of doc/nexttoonz_core_noqt.md): in
// both builds and in the iPad simulator. Its history, its listeners (what
// were its signals), the history texts of tnzcore, and the rules every
// core list of listeners follows (tlistenerlist.h).

#include <gtest/gtest.h>

#include "tlistenerlist.h"
#include "tundo.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

class NamedUndo final : public TUndo {
  std::wstring m_text;

public:
  explicit NamedUndo(const std::wstring &text) : m_text(text) {}
  int getSize() const override { return 100; }
  void undo() const override {}
  void redo() const override {}
  std::wstring getHistoryString() override { return m_text; }
};

class SilentUndo final : public TUndo {
public:
  int getSize() const override { return 100; }
  void undo() const override {}
  void redo() const override {}
};

// Does something when it is undone or done again
class BusyUndo final : public TUndo {
  std::function<void()> m_what;
  int &m_alive;

public:
  BusyUndo(std::function<void()> what, int &alive)
      : m_what(std::move(what)), m_alive(alive) {
    ++m_alive;
  }
  ~BusyUndo() { --m_alive; }
  int getSize() const override { return 100; }
  void undo() const override { m_what(); }
  void redo() const override { m_what(); }
};

class UndoManagerNoQt : public ::testing::Test {
protected:
  TUndoManager *m = TUndoManager::manager();
  std::vector<std::string> heard;
  int id          = 0;
  void SetUp() override {
    m->reset();
    m->setUndoMemorySize(100);
    id = m->addListener([this](TUndoManager::Event e) {
      heard.push_back((e == TUndoManager::Event::HistoryChanged ? "history "
                                                                : "something ") +
                      std::to_string(m->getHistoryCount()) + " " +
                      std::to_string(m->getCurrentHistoryIndex()));
    });
  }
  void TearDown() override {
    m->removeListener(id);
    m->reset();
  }
};

}  // namespace

// The same events, with the same history at each, as the signals of the
// build with Qt (tests/unit/toonzlib/data/handles/undomanager.txt).
TEST_F(UndoManagerNoQt, TellsAsTheHistoryChanges) {
  m->add(new NamedUndo(L"A"));
  m->beginBlock();
  m->add(new NamedUndo(L"B"));
  m->add(new NamedUndo(L"C"));
  m->endBlock();
  m->beginBlock();
  m->endBlock();
  m->undo();
  m->undo();
  m->undo();
  m->redo();
  m->add(new NamedUndo(L"D"));
  m->popUndo(1);
  m->skip();
  m->add(new NamedUndo(L"E"));
  m->reset();
  const std::vector<std::string> expected = {
      "history 1 1", "something 1 1",                  // add(A)
      "history 1 1", "something 1 1", "history 1 1",   // block: B, C
      "something 1 1", "history 2 2",                  // end of the block
      "history 2 1", "history 2 0",                    // undo, undo
      "history 2 1",                                   // redo
      "history 2 2", "something 2 2",                  // add(D)
      "history 2 2", "something 2 2",                  // skip, add(E)
      "history 0 0"};                                  // reset
  EXPECT_EQ(heard, expected);
}

TEST_F(UndoManagerNoQt, HistoryTexts) {
  m->add(new SilentUndo());
  m->beginBlock();
  m->add(new NamedUndo(L"only one"));
  m->endBlock();
  m->beginBlock();
  m->add(new NamedUndo(L"first"));
  m->add(new NamedUndo(L"last, 日本語 %1"));
  m->endBlock();
  m->beginBlock();
  m->add(new SilentUndo());
  m->add(new SilentUndo());
  m->endBlock();
  ASSERT_EQ(m->getHistoryCount(), 4);
  // no translation installed: the English text, in both builds
  EXPECT_EQ(m->getUndoItem(1)->getHistoryString(), L"Unidentified Action");
  EXPECT_EQ(m->getUndoItem(2)->getHistoryString(), L"only one");
  EXPECT_EQ(m->getUndoItem(3)->getHistoryString(),
            L"last, 日本語 %1  etc..");
  EXPECT_EQ(m->getUndoItem(4)->getHistoryString(),
            L"Unidentified Action  etc..");
}

// TUndoScopedBlock exists in both builds since step 16b.
TEST_F(UndoManagerNoQt, AScopedBlockMakesOneEntry) {
  {
    TUndoScopedBlock block;
    m->add(new NamedUndo(L"x"));
    m->add(new NamedUndo(L"y"));
  }
  EXPECT_EQ(m->getHistoryCount(), 1);
  EXPECT_EQ(m->getUndoItem(1)->getHistoryString(), L"y  etc..");
}

// --- the rules of a list of listeners ----------------------------------------

// A tool that hears of the changes may add a step of its own. That discards
// what could be done again: not the step that is at work, while it is.
TEST_F(UndoManagerNoQt, WhatIsAddedMeanwhileComesAfterTheStep) {
  for (bool isBlock : {false, true})
    for (bool isRedo : {false, true}) {
      SCOPED_TRACE(std::string(isBlock ? "a block" : "a step") +
                   (isRedo ? " during redo" : " during undo"));
      m->reset();
      int alive = 0, left = -1, count = -1;
      bool isToAdd = !isRedo;
      m->add(new NamedUndo(L"first"));
      m->add(new BusyUndo(
          [&] {
            if (!isToAdd) return;
            if (isBlock) {
              TUndoScopedBlock block;
              m->add(new NamedUndo(L"meanwhile"));
            } else
              m->add(new NamedUndo(L"meanwhile"));
            left = alive, count = m->getHistoryCount();
          },
          alive));
      m->add(new NamedUndo(L"third"));
      m->undo();
      m->undo();
      if (isRedo) {
        isToAdd = true;
        m->redo();
      }
      EXPECT_EQ(left, 1);
      EXPECT_EQ(count, 3);
      // an undone step is gone, one done again is before the new one
      EXPECT_EQ(alive, isRedo ? 1 : 0);
      EXPECT_EQ(m->getHistoryCount(), isRedo ? 3 : 2);
      EXPECT_EQ(m->getCurrentHistoryIndex(), m->getHistoryCount());
      EXPECT_FALSE(m->redo());
      EXPECT_EQ(m->getUndoItem(m->getHistoryCount())->getHistoryString(),
                L"meanwhile");
      m->reset();  // before what the step refers to is gone
    }
}

TEST(ListenerList, CallsInTheOrderOfAdding) {
  TListenerList<int> list;
  std::vector<std::string> calls;
  list.add([&](int v) { calls.push_back("a" + std::to_string(v)); });
  list.add([&](int v) { calls.push_back("b" + std::to_string(v)); });
  list.notify(1);
  EXPECT_EQ(calls, (std::vector<std::string>{"a1", "b1"}));
}

TEST(ListenerList, AListenerAddedMeanwhileIsCalledFromTheNextTimeOn) {
  TListenerList<> list;
  std::vector<std::string> calls;
  bool added = false;
  list.add([&]() {
    calls.push_back("a");
    if (!added) {
      added = true;
      list.add([&]() { calls.push_back("new"); });
    }
  });
  list.notify();
  list.notify();
  EXPECT_EQ(calls, (std::vector<std::string>{"a", "a", "new"}));
}

TEST(ListenerList, AListenerRemovedMeanwhileIsNotCalledAnyMore) {
  TListenerList<> list;
  std::vector<std::string> calls;
  int b = 0;
  list.add([&]() {
    calls.push_back("a");
    list.remove(b);
  });
  b = list.add([&]() { calls.push_back("b"); });
  list.add([&]() { calls.push_back("c"); });
  list.notify();
  list.notify();
  EXPECT_EQ(calls, (std::vector<std::string>{"a", "c", "a", "c"}));
}

TEST(ListenerList, AListenerMayRemoveItself) {
  TListenerList<> list;
  std::vector<std::string> calls;
  int self = 0;
  self     = list.add([&]() {
    calls.push_back("once");
    list.remove(self);  // its function object lives on until it returns
    calls.push_back("still here");
  });
  list.add([&]() { calls.push_back("next"); });
  list.notify();
  list.notify();
  EXPECT_EQ(calls,
            (std::vector<std::string>{"once", "still here", "next", "next"}));
  EXPECT_FALSE(list.empty());
}

TEST(ListenerList, AListenerMayDestroyTheOwner) {
  auto list = std::make_unique<TListenerList<>>();
  std::vector<std::string> calls;
  list->add([&]() {
    calls.push_back("a");
    list.reset();  // the owner goes
  });
  list->add([&]() { calls.push_back("b"); });
  TListenerList<> *raw = list.get();
  raw->notify();
  EXPECT_EQ(calls, (std::vector<std::string>{"a"}));
  EXPECT_FALSE(list);
}
