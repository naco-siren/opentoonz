// What the tools ask of the interface (tools/toolservices.h): the answer may
// come after the tool has gone on, and without an interface nobody answers.

#include "tools_test_env.h"

#include "tstroke.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/tstageobjecttree.h"
#include "tools/toolutils.h"

#include <functional>

using namespace nexttoonz_test;

namespace {

class Services final : public TToolServices {
public:
  std::vector<std::wstring> questions, items;
  std::function<void(int)> answer;
  int icons = 0;

  void ask(const std::wstring &question, const std::vector<std::wstring> &, int,
           std::function<void(int)> a) override {
    questions.push_back(question);
    answer = a;
  }
  void choose(const std::vector<std::wstring> &names, int,
              std::function<void(int)> a) override {
    items  = names;
    answer = a;
  }
  void splineIconChanged(TStageObjectSpline *) override { ++icons; }
};

class ToolServices : public ToolsTest {
public:
  Services m_services;
  TStageObjectSpline *m_spline = nullptr;

  // The column moves along a path; the brush draws another one.
  void drawPath() {
    open("vector_basic");
    TXsheet *xsh                    = m_scene->getXsheet();
    m_spline                        = xsh->getStageObjectTree()->createSpline();
    std::vector<TThickPoint> points = {
        TThickPoint(-50, 0, 0), TThickPoint(0, 10, 0), TThickPoint(50, 0, 0)};
    m_spline->setStroke(new TStroke(points));
    xsh->getStageObject(TStageObjectId::ColumnId(0))->setSpline(m_spline);
    app().object.setSplineObject(m_spline);
    app().object.setIsSpline(true);
    use(T_Brush, TTool::VectorImage);
    down(TPointD(-90, -60));
    drag(TPointD(-20, 30));
    drag(TPointD(60, 40));
    up(TPointD(95, -35));
  }
  double start() const { return m_spline->getStroke()->getControlPoint(0).x; }

  void TearDown() override {
    if (m_tool) m_tool->onDeactivate();
    app().object.setIsSpline(false);
    app().object.setSplineObject(nullptr);
    ToolsTest::TearDown();
  }
};

}  // namespace

TEST_F(ToolServices, WithoutAnInterfaceNothingIsReplaced) {
  drawPath();
  EXPECT_DOUBLE_EQ(start(), -50);
}

TEST_F(ToolServices, TheAnswerMayComeLater) {
  TToolServices::install(&m_services);
  drawPath();
  ASSERT_EQ(m_services.questions.size(), 1u);
  EXPECT_NE(m_services.questions[0].find(L"motion path"), std::wstring::npos);
  EXPECT_DOUBLE_EQ(start(), -50);
  m_services.answer(1);
  EXPECT_NEAR(start(), -90, 3);
  TUndoManager::manager()->undo();
  EXPECT_DOUBLE_EQ(start(), -50);
}

TEST_F(ToolServices, NoIsNo) {
  TToolServices::install(&m_services);
  drawPath();
  ASSERT_TRUE(m_services.answer);
  m_services.answer(2);
  EXPECT_DOUBLE_EQ(start(), -50);
}

TEST_F(ToolServices, ColumnsAreChosenFromTheNearest) {
  TToolServices::install(&m_services);
  open("pegbar_hierarchy");
  int chosen = -2;
  ToolUtils::chooseColumn(m_scene->getXsheet(), {0, 1},
                          [&chosen](int column) { chosen = column; });
  ASSERT_EQ(m_services.items.size(), 2u);
  EXPECT_EQ(chosen, -2);
  m_services.answer(0);
  EXPECT_EQ(chosen, 1);
  m_services.answer(-1);
  EXPECT_EQ(chosen, -1);
}
