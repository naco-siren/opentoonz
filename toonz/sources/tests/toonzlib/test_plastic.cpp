// tnzext's Plastic skeletons, their deformations and the mesh builder
// (step 12 of doc/nexttoonz_core_noqt.md). Written in step 12a against the
// code as it was; step 12b made the vertex names std::wstring (they were
// QString) and with it fixed known issue 28 for them (decision of
// 2026-11-30): a name that is not ASCII is read back as it was saved. What
// must not change: the names the skeleton gives and keeps, the bytes a
// deformation is saved as (the order of its names included: QString's,
// UTF-16 code units), and the mesh built from a raster.

#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "ext/meshbuilder.h"
#include "ext/plastichandle.h"
#include "ext/plasticskeleton.h"
#include "ext/plasticskeletondeformation.h"

#include "tconvert.h"
#include "tfilepath.h"
#include "tmeshimage.h"
#include "traster.h"
#include "tstream.h"
#include "tsystem.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using nexttoonz_test::makeScratchDir;

namespace {

// the names (std::wstring since step 12b) to and from UTF-8
std::string utf8(const std::wstring &s) { return ::to_string(s); }
std::wstring name(const std::string &s) { return ::to_wstring(s); }

std::string readFile(const TFilePath &fp) {
  std::ifstream in(::to_string(fp.getWideString()), std::ios::binary);
  return std::string(std::istreambuf_iterator<char>(in), {});
}

// root at the origin, a chain of `count` more vertices along x
PlasticSkeletonP chain(int count) {
  PlasticSkeletonP sk(new PlasticSkeleton);
  int v = sk->addVertex(PlasticSkeletonVertex(TPointD(0, 0)), -1);
  for (int i = 1; i <= count; ++i)
    v = sk->addVertex(PlasticSkeletonVertex(TPointD(10.0 * i, 0)), v);
  return sk;
}

}  // namespace

TEST(PlasticNames, TheSkeletonNamesItsVertices) {
  PlasticSkeletonP sk = chain(3);
  ASSERT_EQ(sk->verticesCount(), 4);
  EXPECT_EQ(utf8(sk->vertex(0).name()), "Root");
  EXPECT_EQ(utf8(sk->vertex(1).name()), "Vertex __1");
  EXPECT_EQ(utf8(sk->vertex(2).name()), "Vertex __2");
  EXPECT_EQ(utf8(sk->vertex(3).name()), "Vertex __3");
}

TEST(PlasticNames, NamesStayUnique) {
  PlasticSkeletonP sk = chain(2);
  // a name another vertex has is refused; the same name is fine
  EXPECT_FALSE(sk->setVertexName(2, name("Vertex __1")));
  EXPECT_TRUE(sk->setVertexName(2, name("Vertex __2")));
  EXPECT_TRUE(sk->setVertexName(2, name("Hand")));
  EXPECT_EQ(utf8(sk->vertex(2).name()), "Hand");
  // a new vertex whose default name is taken gets underscores
  ASSERT_TRUE(sk->setVertexName(1, name("Vertex __3")));
  int v = sk->addVertex(PlasticSkeletonVertex(TPointD(30, 0)), 2);
  EXPECT_EQ(utf8(sk->vertex(v).name()), "Vertex __3_");
}

TEST(PlasticNames, TheDeformationFollowsTheNames) {
  PlasticSkeletonP sk = chain(2);
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  EXPECT_EQ(sd->vertexDeformationsCount(), 3);
  EXPECT_NE(sd->vertexDeformation(name("Vertex __1")), nullptr);
  int hook = sd->hookNumber(name("Vertex __1"));
  EXPECT_EQ(sd->hookNumber(1, 1), hook);
  EXPECT_EQ(utf8(sd->vertexName(hook)), "Vertex __1");

  // renaming the vertex renames its deformation, which keeps its hook
  ASSERT_TRUE(sk->setVertexName(1, name("Elbow")));
  EXPECT_EQ(sd->vertexDeformation(name("Vertex __1")), nullptr);
  EXPECT_NE(sd->vertexDeformation(name("Elbow")), nullptr);
  EXPECT_EQ(sd->hookNumber(name("Elbow")), hook);
  EXPECT_EQ(utf8(sd->vertexName(hook)), "Elbow");
  EXPECT_EQ(sd->hookNumber(name("nobody")), -1);
  sd->detach(1);
}

// The vertex deformations are saved in the order of their names, as
// QString orders them: by UTF-16 code units, so a name beyond the BMP
// (U+1D4B3, a surrogate pair from 0xD835) comes before one near its end
// (U+FF5E), where code points would put it after.
TEST(PlasticNames, ADeformationIsSavedInTheOrderOfItsNames) {
  PlasticSkeletonP sk = chain(4);
  ASSERT_TRUE(sk->setVertexName(1, name("\xEF\xBD\x9E")));  // U+FF5E
  ASSERT_TRUE(sk->setVertexName(2, name("\xF0\x9D\x92\xB3")));  // U+1D4B3
  ASSERT_TRUE(sk->setVertexName(3, name("\xC3\x84rm")));  // "Ärm"
  ASSERT_TRUE(sk->setVertexName(4, name("arm")));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  sd->setKeyframe(3.0);

  TFilePath dir = makeScratchDir("plastic_names");
  TFilePath a = dir + "a.xml", b = dir + "b.xml";
  {
    TOStream os(a);
    os.child("deformation") << *sd;
  }
  std::string saved = readFile(a);
  std::vector<size_t> at;
  for (const char *n : {"Root", "arm", "\xC3\x84rm", "\xF0\x9D\x92\xB3",
                        "\xEF\xBD\x9E"}) {
    size_t p = saved.find(std::string("\"") + n + "\"");
    if (p == std::string::npos) p = saved.find(std::string(">") + n + "<");
    if (p == std::string::npos) p = saved.find(n);
    ASSERT_NE(p, std::string::npos) << n << "\n" << saved;
    at.push_back(p);
  }
  // "Root" < "arm" < "Ärm" (U+00C4) < U+1D4B3 < U+FF5E, the first time each
  // name comes (the vertex deformations, saved first)
  for (size_t i = 1; i < at.size(); ++i) EXPECT_LT(at[i - 1], at[i]) << i;

  // Read back (known issue 28, fixed for these names in step 12b): the
  // names come back as they were saved, and so does the file.
  PlasticSkeletonDeformationP back(new PlasticSkeletonDeformation);
  {
    TIStream is(a);
    is.setVersion(VersionNumber(71, 0));  // as a scene file of today
    std::string tag;
    ASSERT_TRUE(is.matchTag(tag));
    is >> *back;
    is.matchEndTag();
  }
  EXPECT_NE(back->vertexDeformation(name("arm")), nullptr);
  EXPECT_NE(back->vertexDeformation(name("\xC3\x84rm")), nullptr);
  EXPECT_NE(back->vertexDeformation(name("\xF0\x9D\x92\xB3")), nullptr);
  {
    TOStream os(b);
    os.child("deformation") << *back;
  }
  EXPECT_EQ(readFile(b), saved);
  sd->detach(1);
}

namespace {

PlasticSkeletonDeformationP loadDeformation(const TFilePath &fp) {
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  TIStream is(fp);
  is.setVersion(VersionNumber(71, 0));  // as a scene file of today
  std::string tag;
  if (!is.matchTag(tag)) return PlasticSkeletonDeformationP();
  is >> *sd;
  is.matchEndTag();
  return sd;
}

void saveDeformation(PlasticSkeletonDeformation &sd, const TFilePath &fp) {
  TOStream os(fp);
  os.child("deformation") << sd;
}

}  // namespace

// The names are read in three places (a skeleton's vertices, a
// deformation's vertex deformations, the pre-release format), all through
// TIStream >> std::wstring since step 12b (TIStream >> QString before, which
// read them wrong, but alike): the skeleton and its deformation pair up by
// name after a reading (decision of 2026-11-30).
TEST(PlasticNames, NamesReadBackStillPairTheSkeletonWithItsDeformation) {
  PlasticSkeletonP sk = chain(2);
  ASSERT_TRUE(sk->setVertexName(1, name("\xC3\x84rm")));          // Ärm
  ASSERT_TRUE(sk->setVertexName(2, name("\xF0\x9D\x92\xB3")));  // U+1D4B3
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  TFilePath fp = makeScratchDir("plastic_pairing") + "a.xml";
  saveDeformation(*sd, fp);
  sd->detach(1);

  PlasticSkeletonDeformationP back = loadDeformation(fp);
  ASSERT_TRUE(back);
  PlasticSkeletonP skBack = back->skeleton(1);
  ASSERT_TRUE(skBack);
  EXPECT_EQ(back->vertexDeformationsCount(), skBack->verticesCount());
  EXPECT_EQ(skBack->vertex(1).name(), name("\xC3\x84rm"));
  EXPECT_EQ(skBack->vertex(2).name(), name("\xF0\x9D\x92\xB3"));
  for (int v = 0; v < skBack->verticesCount(); ++v) {
    SCOPED_TRACE(v);
    EXPECT_NE(back->vertexDeformation(skBack->vertex(v).name()), nullptr);
    EXPECT_EQ(back->vertexDeformation(1, v),
              back->vertexDeformation(skBack->vertex(v).name()));
  }
}

// A file that a version before step 12b read wrong and saved back holds
// the UTF-8 of the wrong characters (U+FFC3 is EF BF 83). Each reading
// used to make the name longer ("\xC3\x84rm" was 4 characters after one
// round, 8 after two); since step 12b such a file reads as what it holds,
// and stays so (decision of 2026-11-30): no worse than it was.
TEST(PlasticNames, ANameReadWrongBeforeStaysAsItIs) {
  const std::wstring wrong = {wchar_t(0xFFC3), wchar_t(0xFF84), L'r', L'm'};
  PlasticSkeletonP sk = chain(1);
  ASSERT_TRUE(sk->setVertexName(1, wrong));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  TFilePath dir = makeScratchDir("plastic_rounds");
  saveDeformation(*sd, dir + "0.xml");
  sd->detach(1);
  // the file as the old version left it
  EXPECT_NE(readFile(dir + "0.xml").find("\xEF\xBF\x83\xEF\xBE\x84rm"),
            std::string::npos);

  PlasticSkeletonDeformationP once = loadDeformation(dir + "0.xml");
  ASSERT_TRUE(once);
  EXPECT_EQ(once->skeleton(1)->vertex(1).name(), wrong);
  saveDeformation(*once, dir + "1.xml");
  EXPECT_EQ(readFile(dir + "1.xml"), readFile(dir + "0.xml"));

  PlasticSkeletonDeformationP twice = loadDeformation(dir + "1.xml");
  ASSERT_TRUE(twice);
  EXPECT_EQ(twice->skeleton(1)->vertex(1).name(), wrong);
}

// With ASCII names, read back and saved again: the same bytes.
TEST(PlasticNames, AnAsciiDeformationRoundTrips) {
  PlasticSkeletonP sk = chain(3);
  ASSERT_TRUE(sk->setVertexName(2, name("Elbow")));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  sd->setKeyframe(3.0);
  TFilePath dir = makeScratchDir("plastic_roundtrip");
  TFilePath a = dir + "a.xml", b = dir + "b.xml";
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
  {
    TOStream os(b);
    os.child("deformation") << *back;
  }
  EXPECT_EQ(readFile(b), readFile(a));
  sd->detach(1);
}

// The mesh built from a raster (step 12d replaces, or keeps, the GLU
// tessellation inside): its vertices, edges and faces, pinned.
TEST(MeshBuilder, BuildsTheSameMesh) {
  TRaster32P ras(120, 80);
  ras->fill(TPixel32::Transparent);
  // an opaque ellipse with a square hole
  for (int y = 0; y < 80; ++y)
    for (int x = 0; x < 120; ++x) {
      double dx = (x - 60) / 55.0, dy = (y - 40) / 35.0;
      bool inside = dx * dx + dy * dy <= 1.0;
      bool hole   = x >= 50 && x < 70 && y >= 30 && y < 50;
      if (inside && !hole) ras->pixels(y)[x] = TPixel32(200, 40, 40, 255);
    }
  MeshBuilderOptions options;
  options.m_margin                 = 2;
  options.m_targetEdgeLength       = 12.0;
  options.m_targetMaxVerticesCount = 1000;
  options.m_transparentColor       = TPixel64::Transparent;
  TMeshImageP mi = buildMesh(ras, options);
  ASSERT_TRUE(mi);

  // a digest of every mesh: counts and the coordinates at 1/1000 pixel
  std::ostringstream digest;
  unsigned long long hash = 1469598103934665603ull;  // FNV-1a
  auto mix = [&](long long v) {
    for (int i = 0; i < 8; ++i) {
      hash ^= (unsigned long long)((v >> (8 * i)) & 0xff);
      hash *= 1099511628211ull;
    }
  };
  for (const TTextureMeshP &mesh : mi->meshes()) {
    digest << mesh->verticesCount() << "/" << mesh->edgesCount() << "/"
           << mesh->facesCount() << " ";
    for (int v = 0; v < mesh->verticesCount(); ++v) {
      mix((long long)std::llround(mesh->vertex(v).P().x * 1000));
      mix((long long)std::llround(mesh->vertex(v).P().y * 1000));
    }
    for (int f = 0; f < mesh->facesCount(); ++f) {
      int v0, v1, v2;
      mesh->faceVertices(f, v0, v1, v2);
      mix(v0), mix(v1), mix(v2);
    }
  }
  char hex[17];
  snprintf(hex, sizeof hex, "%016llx", hash);
  // as built before step 12 (macOS and Linux alike, or the test says which)
  EXPECT_EQ(digest.str() + hex, "74/190/116 1b05ae19a0f45301");
}
