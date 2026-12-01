// tnzext's Plastic skeletons, their deformations and the mesh builder, as
// they are before step 12 of doc/nexttoonz_core_noqt.md (step 12a: tests
// only). Step 12b changes the type of the vertex names (QString today),
// 12c moves tnzext's OpenGL out, 12d the mesh builder's tessellation: these
// tests pin what must not change: the names the skeleton gives and keeps,
// the bytes a deformation is saved as (the order of its names included),
// and the mesh built from a raster.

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

#include <QString>

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using nexttoonz_test::makeScratchDir;

namespace {

// the names as UTF-8: the one place to change when step 12b changes their
// type
std::string utf8(const QString &s) { return s.toStdString(); }
QString name(const std::string &s) { return QString::fromStdString(s); }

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

  // Read back: the names that are not ASCII come back wrong (known issue
  // 28: TIStream >> QString sign-extends every byte from 0x80 up, so the
  // two bytes of "\xC3\x84" become U+FFC3 and U+FF84). Pinned as it is.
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
  EXPECT_EQ(back->vertexDeformation(name("\xC3\x84rm")), nullptr);
  QString garbled;
  garbled.append(QChar(ushort(0xFFC3))).append(QChar(ushort(0xFF84))).append("rm");
  EXPECT_NE(back->vertexDeformation(garbled), nullptr);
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
// TIStream >> QString: a name read wrong is read wrong the same way
// everywhere, so the skeleton and its deformation still pair up by name.
// Step 12b must keep them on one decoding (decision of 2026-11-30).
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
  for (int v = 0; v < skBack->verticesCount(); ++v) {
    SCOPED_TRACE(v);
    EXPECT_NE(back->vertexDeformation(skBack->vertex(v).name()), nullptr);
    EXPECT_EQ(back->vertexDeformation(1, v),
              back->vertexDeformation(skBack->vertex(v).name()));
  }
}

// A file read wrong and saved back holds the UTF-8 of the wrong characters
// (U+FFC3 is EF BF 83). Today each reading turns every byte of it into a
// character again, so the name grows at each round: "\xC3\x84rm" is 4
// characters after one, 8 after two. After step 12b such a file reads as
// what it holds, and stays so (decision of 2026-11-30).
TEST(PlasticNames, ANameReadWrongGrowsAtEachRoundTrip) {
  PlasticSkeletonP sk = chain(1);
  ASSERT_TRUE(sk->setVertexName(1, name("\xC3\x84rm")));
  PlasticSkeletonDeformationP sd(new PlasticSkeletonDeformation);
  sd->attach(1, sk.getPointer());
  TFilePath dir = makeScratchDir("plastic_rounds");
  saveDeformation(*sd, dir + "0.xml");
  sd->detach(1);

  PlasticSkeletonDeformationP once = loadDeformation(dir + "0.xml");
  ASSERT_TRUE(once);
  EXPECT_EQ(once->skeleton(1)->vertex(1).name().size(), 4);
  saveDeformation(*once, dir + "1.xml");
  // the file now holds EF BF 83 EF BE 84 "rm"
  EXPECT_NE(readFile(dir + "1.xml").find("\xEF\xBF\x83\xEF\xBE\x84rm"),
            std::string::npos);

  PlasticSkeletonDeformationP twice = loadDeformation(dir + "1.xml");
  ASSERT_TRUE(twice);
  EXPECT_EQ(twice->skeleton(1)->vertex(1).name().size(), 8);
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
