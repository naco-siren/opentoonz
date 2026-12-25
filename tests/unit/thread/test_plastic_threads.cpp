// Plastic deformations solved on several threads at once (step 12a of
// doc/nexttoonz_core_noqt.md, known issue 43): PlasticDeformer::compile()
// factorizes with SuperLU, where ThreadSanitizer saw races when render
// threads solved at the same time (step 9b). Here eight threads each
// compile and deform the same mesh with their own deformer, many times;
// every result must be the one a single thread gets, bit for bit. Under
// ThreadSanitizer this test is where issue 43 showed (step 12a). Since step
// 12e tlin warms SuperLU up once, before the first factorization, and the
// test gives no report (with a warm-up matrix too small to reach the two
// functions concerned, it gave four a run).

#include <gtest/gtest.h>

#include "ext/meshbuilder.h"
#include "ext/plasticdeformer.h"
#include "ext/plastichandle.h"
#include "ext/plasticskeleton.h"

#include "tmeshimage.h"
#include "traster.h"

#include <cmath>
#include <thread>
#include <vector>

namespace {

TTextureMeshP ellipseMesh() {
  TRaster32P ras(160, 100);
  ras->fill(TPixel32::Transparent);
  for (int y = 0; y < 100; ++y)
    for (int x = 0; x < 160; ++x) {
      double dx = (x - 80) / 75.0, dy = (y - 50) / 45.0;
      if (dx * dx + dy * dy <= 1.0) ras->pixels(y)[x] = TPixel32(0, 0, 0, 255);
    }
  MeshBuilderOptions options;
  options.m_margin                 = 2;
  options.m_targetEdgeLength       = 8.0;
  options.m_targetMaxVerticesCount = 2000;
  options.m_transparentColor       = TPixel64::Transparent;
  TMeshImageP mi = buildMesh(ras, options);
  return mi && !mi->meshes().empty() ? mi->meshes().front() : TTextureMeshP();
}

// a chain of handles across the ellipse, and where they are moved to
void handles(std::vector<PlasticHandle> &from, std::vector<TPointD> &to) {
  PlasticSkeleton sk;
  int v = sk.addVertex(PlasticSkeletonVertex(TPointD(20, 50)), -1);
  for (int i = 1; i <= 5; ++i)
    v = sk.addVertex(PlasticSkeletonVertex(TPointD(20 + 24.0 * i, 50)), v);
  from = sk.verticesToHandles();
  to.clear();
  for (size_t i = 0; i < from.size(); ++i) {
    double a = 0.15 * i;
    to.push_back(TPointD(20 + 24.0 * i * std::cos(a), 50 + 24.0 * i * std::sin(a)));
  }
}

std::vector<double> solve(const TTextureMeshP &mesh,
                          const std::vector<PlasticHandle> &from,
                          const std::vector<TPointD> &to) {
  PlasticDeformer deformer;
  deformer.initialize(mesh);
  if (!deformer.compile(from)) return {};
  std::vector<double> coords(2 * mesh->verticesCount());
  deformer.deform(to.data(), coords.data());
  return coords;
}

}  // namespace

TEST(PlasticThreads, EightThreadsSolveAsOneDoes) {
  TTextureMeshP mesh = ellipseMesh();
  ASSERT_TRUE(mesh);
  ASSERT_GT(mesh->verticesCount(), 50);
  std::vector<PlasticHandle> from;
  std::vector<TPointD> to;
  handles(from, to);

  // The threads solve first, before anything in this process has: SuperLU
  // 4.1 sets some constants on its first call (function-local statics in
  // dpanel_bmod.c and dcolumn_dfs.c), which is where render threads met
  // (known issue 43). The single thread's solution comes after.
  std::vector<std::vector<double>> results(8 * 20);
  std::vector<std::thread> threads;
  for (int t = 0; t < 8; ++t)
    threads.emplace_back([&, t] {
      for (int i = 0; i < 20; ++i) results[t * 20 + i] = solve(mesh, from, to);
    });
  for (std::thread &t : threads) t.join();

  const std::vector<double> reference = solve(mesh, from, to);
  ASSERT_FALSE(reference.empty());
  int differ = 0, failed = 0;
  for (const std::vector<double> &r : results)
    if (r.empty())
      ++failed;
    else if (r != reference)
      ++differ;
  EXPECT_EQ(failed, 0);
  EXPECT_EQ(differ, 0) << "of 160 solutions on 8 threads";
}
