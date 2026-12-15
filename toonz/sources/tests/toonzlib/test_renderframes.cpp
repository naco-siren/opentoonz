// The frames the application's Render command computes
// (toonz/renderframes.h, out of rendercommand.cpp in step 20.1a of
// doc/nexttoonz_core_noqt.md): the same numbers, to the last bit, as the code
// that was in RenderCommand::init() and rasterRender(), kept here.

#include "toonz/renderframes.h"

#include "tutil.h"

#include <gtest/gtest.h>

#include <cstring>
#include <vector>

namespace {

// RenderCommand as it was before the step: init(), and the loops' m_r
struct RenderCommandAsItWas {
  int m_r0, m_r1, m_step, m_numFrames = 0;
  double m_r = 0, m_stepd = 1, m_timeStretchFactor = 1;

  bool init(int frameCount, double stretchFrom, double stretchTo) {
    if (m_r0 == 0 && m_r1 == -1) {
      m_r0 = 0;
      m_r1 = frameCount - 1;
    }
    if (m_r0 < 0) m_r0 = 0;
    if (m_r1 >= frameCount) m_r1 = frameCount - 1;
    if (m_r1 < m_r0) return false;

    m_timeStretchFactor = stretchTo / stretchFrom;
    m_stepd             = m_step / m_timeStretchFactor;

    int stretchedR0 = tfloor(m_r0 * m_timeStretchFactor);
    int stretchedR1 = tceil((m_r1 + 1) * m_timeStretchFactor) - 1;

    m_r         = stretchedR0 / m_timeStretchFactor;
    m_numFrames = (stretchedR1 - stretchedR0) / m_step + 1;
    return true;
  }
  std::vector<double> frames() {
    std::vector<double> out;
    for (int i = 0; i < m_numFrames; ++i, m_r += m_stepd) out.push_back(m_r);
    return out;
  }
};

bool sameBits(const std::vector<double> &a, const std::vector<double> &b) {
  return a.size() == b.size() &&
         (a.empty() ||
          std::memcmp(a.data(), b.data(), a.size() * sizeof(double)) == 0);
}

}  // namespace

TEST(RenderFrames, AreTheOnesTheRenderCommandTook) {
  const double stretches[][2] = {{25, 25}, {25, 50}, {50, 25},  {100, 30},
                                 {30, 100}, {24, 25}, {1, 1000}, {1000, 1},
                                 {7, 3}};
  int compared = 0;
  for (const auto &s : stretches)
    for (int frameCount : {0, 1, 2, 24, 100})
      for (int r0 : {-3, 0, 1, 10, 23, 99})
        for (int r1 : {-1, 0, 1, 10, 19, 23, 99, 200})
          for (int step : {1, 2, 3, 7, 150}) {
            SCOPED_TRACE(testing::Message()
                         << s[0] << " to " << s[1] << ", " << frameCount
                         << " frames, " << r0 << " to " << r1 << " by "
                         << step);
            RenderCommandAsItWas was{r0, r1, step};
            const bool some = was.init(frameCount, s[0], s[1]);
            int from = r0, to = r1;
            ASSERT_EQ(clampRenderRange(from, to, frameCount), some);
            ASSERT_EQ(from, was.m_r0);
            ASSERT_EQ(to, was.m_r1);
            if (!some) continue;
            const RenderFrames now =
                applicationRenderFrames(from, to, step, s[0], s[1]);
            const double half = 0.5 / was.m_timeStretchFactor;
            ASSERT_EQ(std::memcmp(&half, &now.m_halfFrame, sizeof half), 0);
            ASSERT_TRUE(sameBits(now.m_frames, was.frames()));
            ++compared;
          }
  EXPECT_GT(compared, 1000);
}

// The numbers themselves, which tcomposer takes too since known issue 104
TEST(RenderFrames, OfATimeStretch) {
  // twice as long, frames 11 to 20: those frames, by halves
  RenderFrames f = applicationRenderFrames(10, 19, 1, 25, 50);
  ASSERT_EQ(f.m_frames.size(), 20u);
  EXPECT_EQ(f.m_frames.front(), 10.0);
  EXPECT_EQ(f.m_frames[1], 10.5);
  EXPECT_EQ(f.m_frames.back(), 19.5);
  EXPECT_EQ(f.m_halfFrame, 0.25);
  // 100 to 30, 11 frames: 3.3, rounded up
  EXPECT_EQ(applicationRenderFrames(0, 10, 1, 100, 30).m_frames.size(), 4u);
  // none: the frames of the range
  f = applicationRenderFrames(2, 8, 3, 25, 25);
  EXPECT_EQ(f.m_frames, (std::vector<double>{2, 5, 8}));
  EXPECT_EQ(f.m_halfFrame, 0.5);
}
