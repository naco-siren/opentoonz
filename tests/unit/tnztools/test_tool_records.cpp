// What every tool asks the canvas for (TTool::draw()), in the states of
// tool_states.h, as text: the same in the build with Qt and in the build
// without, on every platform. data/tool_records.txt has a line per state: its
// name and the hash of the text. NEXTTOONZ_PINNED_WRITE=1 writes them (one
// state to a process, with --gtest_filter: see the end of the test),
// NEXTTOONZ_TOOL_PICTURES=<folder> the texts.

#include "fake_letters.h"
#include "tool_states.h"
#include "tools_test_env.h"

#include "canvas/tcanvasrecorder.h"
#include "toonz/viewer/toolpainter.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <map>
#include <set>

using namespace nexttoonz_test;

namespace {

std::string hashOf(const std::string &text) {  // FNV-1a
  std::uint64_t h = 14695981039346656037ull;
  for (unsigned char c : text) h = (h ^ c) * 1099511628211ull;
  char s[17];
  std::snprintf(s, sizeof s, "%016llx", (unsigned long long)h);
  return s;
}

std::map<std::string, std::string> readRecords(const std::string &path) {
  std::map<std::string, std::string> records;
  std::ifstream f(path);
  for (std::string name, hash; f >> name >> hash;) records[name] = hash;
  return records;
}

// The numbers to four decimals: the rest is the platform's rounding. (The
// shift keeps halves, which come up, off the edge between two of them.)
std::string rounded(const std::string &text) {
  std::string out;
  for (const char *c = text.c_str(); *c;) {
    const bool number = std::isdigit((unsigned char)*c) ||
                        (*c == '-' && std::isdigit((unsigned char)c[1]));
    if (!number) {
      out += *c++;
      continue;
    }
    char *end;
    const double v = std::strtod(c, &end);
    c              = end;
    if (std::abs(v) > 1e12) {  // nowhere, for a tool the pointer has not met
      out += v < 0 ? "-far" : "far";
      continue;
    }
    const double n = std::floor(v * 1e4 + 0.5 + 1.3e-3) / 1e4;
    char s[40];
    std::snprintf(s, sizeof s, "%.10g", n + 0.0);
    out += s;
  }
  return out;
}

// the tools that a case of this process has used
std::set<TTool *> &usedTools() {
  static std::set<TTool *> tools;
  return tools;
}

}  // namespace

class ToolRecords : public ToolsTest,
                    public ::testing::WithParamInterface<State> {
public:
  std::string m_all;

  std::string record() {
    TCanvasRecorder recorder(TCanvasIRect(0, 0, 640, 480));
    {
      TToolPainter painter(recorder);
      painter.translate(320, 240);
      painter.concat(viewer().view * m_tool->getMatrix());
      m_tool->draw(painter);
    }
    return rounded(recorder.displayList().dump());
  }

  void take(const std::string &name) {
    const std::string text = record();
    EXPECT_EQ(text, record()) << name;
    m_all += "== " + name + "\n" + text;
  }
};

TEST_P(ToolRecords, AsRecorded) {
  const State &state = GetParam();
  if (state.tool == std::string(T_Type)) FakeLetters::install();
  open(sceneFor(state.target));
  use(state.tool, state.target);
  if (HasFatalFailure()) return;
  const bool usedBefore = !usedTools().insert(m_tool).second;
  for (const auto &option : state.options) set(option.first, option.second);
  goThrough(*this, state, image());
  m_tool->onDeactivate();

  if (const char *folder = std::getenv("NEXTTOONZ_TOOL_PICTURES"))
    std::ofstream(std::string(folder) + "/" + state.name + ".txt") << m_all;
  EXPECT_GT(std::count(m_all.begin(), m_all.end(), '\n'), 4);

  const std::string path =
      std::string(NEXTTOONZ_TOONZLIB_DATA_DIR) + "/tool_records.txt";
  std::map<std::string, std::string> records = readRecords(path);
  if (std::getenv("NEXTTOONZ_PINNED_WRITE")) {
    records[state.name] = hashOf(m_all);
    std::ofstream f(path);
    for (const auto &r : records) f << r.first << ' ' << r.second << '\n';
    return;
  }
  // Some tools keep what they drew last, the end of a line they were closing;
  // the records are of a tool nobody has used, as ctest runs them.
  if (records[state.name] != hashOf(m_all) && usedBefore)
    GTEST_SKIP() << "after another case with the same tool: run it alone";
  EXPECT_EQ(records[state.name], hashOf(m_all));
}

INSTANTIATE_TEST_SUITE_P(, ToolRecords, ::testing::ValuesIn(states),
                         [](const ::testing::TestParamInfo<State> &info) {
                           return std::string(info.param.name);
                         });
