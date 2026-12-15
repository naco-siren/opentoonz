// tnzext without Qt (step 12f of doc/nexttoonz_core_noqt.md): Plastic
// skeletons, their deformations and their solution, in both builds and in
// the iPad simulator. The mesh builder is not here: it tessellates with GLU
// and stays on the desktop (in tnzglview since step 12c; its test is in the
// toonzlib tests), so the mesh is made in code.
//
// The solution is pinned within tolerances, not bit for bit: macOS and the
// iPad simulator build the same SuperLU 4.1 and take BLAS from Accelerate,
// but the simulator has its own Accelerate and libm, whose dgemv, dtrsv and
// cos differ from macOS's in the last bits on the same CPU, and here 113 of
// the 238 coordinates differ, by up to 3.3e-13 (step 12f, section 8.51 of
// doc/nexttoonz_core_noqt.md). Linux uses its own SuperLU and BLAS.

#include <gtest/gtest.h>

#include "ext/plasticdeformer.h"
#include "ext/plastichandle.h"
#include "ext/plasticskeleton.h"
#include "ext/plasticskeletondeformation.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "tmeshimage.h"
#include "tstream.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

PlasticSkeletonP chain(int count) {
  PlasticSkeletonP sk(new PlasticSkeleton);
  int v = sk->addVertex(PlasticSkeletonVertex(TPointD(0, 0)), -1);
  for (int i = 1; i <= count; ++i)
    v = sk->addVertex(PlasticSkeletonVertex(TPointD(10.0 * i, 0)), v);
  return sk;
}

// a grid of cols x rows cells, each cut into two triangles
TTextureMeshP grid(int cols, int rows, double cell) {
  TTextureMeshP mesh(new TTextureMesh);
  for (int r = 0; r <= rows; ++r)
    for (int c = 0; c <= cols; ++c)
      mesh->addVertex(TTextureVertex(RigidPoint(c * cell, r * cell, 1.0)));
  auto at = [cols](int c, int r) { return r * (cols + 1) + c; };
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      mesh->addFace(at(c, r), at(c + 1, r), at(c + 1, r + 1));
      mesh->addFace(at(c, r), at(c + 1, r + 1), at(c, r + 1));
    }
  return mesh;
}

std::string readFile(const std::filesystem::path &p) {
  std::ifstream in(p, std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

}  // namespace

TEST(PlasticNoQt, NamesAreGivenAndFollowed) {
  PlasticSkeletonP sk = chain(2);
  EXPECT_EQ(sk->vertex(0).name(), L"Root");
  EXPECT_EQ(sk->vertex(1).name(), L"Vertex __1");
  EXPECT_FALSE(sk->setVertexName(2, L"Vertex __1"));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  int hook = sd->hookNumber(L"Vertex __1");
  ASSERT_TRUE(sk->setVertexName(1, L"Elbow"));
  EXPECT_EQ(sd->hookNumber(L"Elbow"), hook);
  EXPECT_EQ(sd->vertexName(hook), L"Elbow");
  sd->detach(1);
}

// QString's order (UTF-16 code units), as the toonzlib test checks with the
// file's bytes: beyond the BMP before U+FF5E
TEST(PlasticNoQt, NamesSortAsUtf16) {
  PlasticNameLess less;
  const std::wstring beyond = ::to_wstring(std::string("\xF0\x9D\x92\xB3"));
  const std::wstring high   = ::to_wstring(std::string("\xEF\xBD\x9E"));
  EXPECT_TRUE(less(beyond, high));
  EXPECT_FALSE(less(high, beyond));
  EXPECT_TRUE(less(L"Root", L"arm"));
  EXPECT_TRUE(less(L"arm", L"arms"));
  EXPECT_FALSE(less(L"arm", L"arm"));
}

TEST(PlasticNoQt, ADeformationRoundTrips) {
  PlasticSkeletonP sk = chain(3);
  ASSERT_TRUE(sk->setVertexName(1, ::to_wstring(std::string("\xC3\x84rm"))));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  sd->setKeyframe(2.0);
  std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "nexttoonz_plastic_noqt";
  std::filesystem::create_directories(dir);
  TFilePath a(::to_wstring((dir / "a.xml").string())),
      b(::to_wstring((dir / "b.xml").string()));
  {
    TOStream os(a);
    os.child("deformation") << *sd;
  }
  PlasticSkeletonDeformationP back(new PlasticSkeletonDeformation);
  {
    TIStream is(a);
    is.setVersion(VersionNumber(71, 0));
    std::string tag;
    ASSERT_TRUE(is.matchTag(tag));
    is >> *back;
    is.matchEndTag();
  }
  EXPECT_NE(back->vertexDeformation(::to_wstring(std::string("\xC3\x84rm"))),
            nullptr);
  {
    TOStream os(b);
    os.child("deformation") << *back;
  }
  EXPECT_EQ(readFile(dir / "b.xml"), readFile(dir / "a.xml"));
  sd->detach(1);
  std::filesystem::remove_all(dir);
}

TEST(PlasticNoQt, SolvesTheSameDeformation) {
  TTextureMeshP mesh = grid(16, 6, 10.0);  // 160 x 60
  ASSERT_EQ(mesh->verticesCount(), 17 * 7);

  PlasticSkeleton sk;
  int v = sk.addVertex(PlasticSkeletonVertex(TPointD(5, 30)), -1);
  for (int i = 1; i <= 5; ++i)
    v = sk.addVertex(PlasticSkeletonVertex(TPointD(5 + 30.0 * i, 30)), v);
  std::vector<PlasticHandle> from = sk.verticesToHandles();
  std::vector<TPointD> to;
  for (size_t i = 0; i < from.size(); ++i) {
    double a = 0.12 * i;
    to.push_back(TPointD(5 + 30.0 * i * std::cos(a), 30 + 30.0 * i * std::sin(a)));
  }

  PlasticDeformer deformer;
  deformer.initialize(mesh);
  ASSERT_TRUE(deformer.compile(from));
  std::vector<double> coords(2 * mesh->verticesCount());
  deformer.deform(to.data(), coords.data());

  // a few vertices, within 1e-9, on every platform (as macOS solved them)
  const int corner = 16, far = 17 * 7 - 1;
  for (double c : coords) ASSERT_TRUE(std::isfinite(c));
  char text[256];
  snprintf(text, sizeof text, "%.12f %.12f %.12f %.12f %.12f %.12f",
           coords[0], coords[1], coords[2 * corner], coords[2 * corner + 1],
           coords[2 * far], coords[2 * far + 1]);
  SCOPED_TRACE(text);
  EXPECT_NEAR(coords[0], 4.334653921245, 1e-9);
  EXPECT_NEAR(coords[1], -0.340755130510, 1e-9);
  EXPECT_NEAR(coords[2 * corner], 156.380809018754, 1e-9);
  EXPECT_NEAR(coords[2 * corner + 1], 101.896371853992, 1e-9);
  EXPECT_NEAR(coords[2 * far], 103.539080008629, 1e-9);
  EXPECT_NEAR(coords[2 * far + 1], 131.957769585539, 1e-9);

  // every coordinate, summed: x, y, and weighted by position (which a swap
  // of two vertices would change); about 1e-12 of each sum
  double sx = 0, sy = 0, sw = 0;
  for (size_t i = 0; i < coords.size(); ++i) {
    (i % 2 ? sy : sx) += coords[i];
    sw += (i + 1) * coords[i];
  }
  snprintf(text, sizeof text, "%.12f %.12f %.12f", sx, sy, sw);
  SCOPED_TRACE(text);
  EXPECT_NEAR(sx, 8660.632714143554, 1e-8);
  EXPECT_NEAR(sy, 7249.789543703733, 1e-8);
  EXPECT_NEAR(sw, 2018306.829721851274, 1e-6);
}

// Known issue 5: a point on an edge of the mesh belongs to the faces on its
// sides. It belonged to none when their vertices came in counterclockwise
// order: in grid(), the bottom and right sides' middles and the corner
// (40, 0), 6 points; in the meshes the application makes, inner edges too.
// A skeleton handle there was left out of the deformation.
TEST(PlasticNoQt, AHandleOnAnEdgeIsKept) {
  TTextureMeshP mesh = grid(4, 4, 10.0);
  // every vertex, and the middle of every edge
  int lost = 0;
  for (int f = 0; f < mesh->facesCount(); ++f) {
    int v[3];
    mesh->faceVertices(f, v[0], v[1], v[2]);
    for (int i = 0; i < 3; ++i) {
      const TPointD a = mesh->vertex(v[i]).P(),
                    b = mesh->vertex(v[(i + 1) % 3]).P();
      if (mesh->faceContaining(a) < 0) ++lost;
      if (mesh->faceContaining((a + b) * 0.5) < 0) ++lost;
    }
  }
  EXPECT_EQ(lost, 0);
  EXPECT_LT(mesh->faceContaining(TPointD(41, 20)), 0);

  // handles along the bottom side (y = 0), stretched to the right; and the
  // same just above it. They were all left out: no deformation at all.
  auto stretch = [&](double y) {
    std::vector<PlasticHandle> from;
    std::vector<TPointD> to;
    for (int i = 0; i < 4; ++i) {
      from.push_back(PlasticHandle(TPointD(5 + 10.0 * i, y)));
      to.push_back(TPointD(5 + 15.0 * i, y));
    }
    PlasticDeformer deformer;
    deformer.initialize(mesh);
    EXPECT_TRUE(deformer.compile(from));
    std::vector<double> coords(2 * mesh->verticesCount());
    deformer.deform(to.data(), coords.data());
    return coords;
  };
  std::vector<double> on = stretch(0), off = stretch(0.001);
  ASSERT_EQ(on.size(), off.size());
  double worst = 0;
  for (size_t i = 0; i < on.size(); ++i)
    worst = std::max(worst, std::abs(on[i] - off[i]));
  EXPECT_LT(worst, 0.05);
  // stretched: the bottom right corner, at x = 40, is further right
  EXPECT_GT(on[2 * 4], 50.0);
}
