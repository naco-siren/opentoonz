// The shader fxs' programs on the CPU (core/stdfx/shaderprogramscpu.cpp)
// against their GLSL files on this machine's OpenGL: step 9 of
// doc/nexttoonz_phase3_canvas.md.
//
// NEXTTOONZ_SHADER_DUMP=<folder> writes both pictures of each, as
// <name>_<case>_{gl,cpu}.png.

#include "gl_driver.h"
#include "toonzlib_test_env.h"

#include <gtest/gtest.h>

#include "stdfx/shaderprograms.h"

#include "tconst.h"
#include "tstream.h"

#include <QImage>

#include <chrono>
#include <cmath>
#include <cstdlib>

namespace {

ShaderInterface interfaceOf(const std::string &name) {
  ShaderInterface si;
  TIStream is(TFilePath(std::string(NEXTTOONZ_STUFF_DIR) + "/library/shaders/" +
                        name + ".xml"));
  is >> si;
  return si;
}

// The parameters' defaults, but for those given
ShaderValues valuesOf(const ShaderInterface &si,
                      const std::vector<ShaderValue> &given) {
  ShaderValues values;
  for (const ShaderInterface::Parameter &param : si.parameters()) {
    ShaderValue value;
    value.name = param.m_name;
    value.type = param.m_type;
    if (value.type == ShaderInterface::BOOL)
      value.i = param.m_default.m_bool;
    else if (value.type == ShaderInterface::INT)
      value.i = param.m_default.m_int;
    else if (value.type == ShaderInterface::FLOAT)
      value.v[0] = param.m_default.m_float;
    else if (value.type == ShaderInterface::VEC2)
      value.v[0] = param.m_default.m_vec2[0],
      value.v[1] = param.m_default.m_vec2[1];
    else
      for (int c = 0; c < 4; ++c)
        value.v[c] = param.m_default.m_rgba[c] / 255.0f;
    for (const ShaderValue &g : given)
      if (g.name == value.name) {
        value.i = g.i;
        std::copy(g.v, g.v + 4, value.v);
      }
    values.push_back(value);
  }
  return values;
}

ShaderValue number(const char *name, float x, float y = 0) {
  ShaderValue value;
  value.name = name;
  value.v[0] = x, value.v[1] = y;
  value.i = (int)x;
  return value;
}

// Premultiplied, with every alpha, hard edges and bright spots
TRaster32P picture(int lx, int ly, int seed) {
  TRaster32P ras(lx, ly);
  for (int y = 0; y < ly; ++y)
    for (int x = 0; x < lx; ++x) {
      const int m   = (x / 16 + y / 16 + seed) % 3 ? 255 : (x * 7 + seed) % 256;
      const auto on = [m](int c) { return (c % 256) * m / 255; };
      ras->pixels(y)[x] =
          (x * 5 + y * 3 + seed) % 97 == 0
              ? TPixel32(m, m, m, m)
              : TPixel32(on(x * 2 + seed), on(y * 2), on(x + y + 90 * seed), m);
    }
  return ras;
}

struct Case {
  std::string name;
  std::vector<ShaderValue> given;
  TAffine worldToOutput;
  int inputs;
};

TRasterP draw(ShaderPrograms &programs, const Case &c, const TRasterP &out,
              bool withInputs = true) {
  const ShaderInterface si = interfaceOf(c.name);
  std::vector<ShaderInput> inputs;
  for (int p = 0; p < c.inputs; ++p) {
    // more than the output, as the ports' program asks for
    const int margin = 40;
    ShaderInput input;
    if (withInputs)
      input.raster =
          picture(out->getLx() + 2 * margin, out->getLy() + 2 * margin, p + 1);
    input.inputToOutput =
        TTranslation(-margin, -margin) *
        TScale(out->getLx() + 2 * margin, out->getLy() + 2 * margin);
    input.outputToInput = input.inputToOutput.inv();
    inputs.push_back(input);
  }
  programs.draw(si, valuesOf(si, c.given), c.worldToOutput, inputs,
                TRaster64P(out) ? 64 : 32, out);
  return out;
}

void dump(const TRaster32P &ras, const std::string &name) {
  const char *folder = std::getenv("NEXTTOONZ_SHADER_DUMP");
  if (!folder) return;
  QImage image(ras->getLx(), ras->getLy(), QImage::Format_ARGB32_Premultiplied);
  for (int y = 0; y < ras->getLy(); ++y)
    for (int x = 0; x < ras->getLx(); ++x) {
      const TPixel32 p = ras->pixels(ras->getLy() - 1 - y)[x];
      image.setPixel(x, y, qRgba(p.r, p.g, p.b, p.m));
    }
  image.save(QString("%1/%2.png").arg(folder, QString::fromStdString(name)));
}

struct Difference {
  double over        = 0;      // the share of pixels that differ by more than 2
  int most           = 0;      // the most a channel differs by
  double mean        = 0;      // of the channels' differences
  double means[2][4] = {{0}};  // each picture's channels
  double spread[2]   = {0, 0};  // and the green's standard deviation
};

Difference compare(const TRaster32P &a, const TRaster32P &b) {
  Difference d;
  const double n    = double(a->getLx()) * a->getLy();
  double squares[2] = {0, 0};
  for (int y = 0; y < a->getLy(); ++y)
    for (int x = 0; x < a->getLx(); ++x) {
      const TPixel32 p[2] = {a->pixels(y)[x], b->pixels(y)[x]};
      const int c[2][4]   = {{p[0].r, p[0].g, p[0].b, p[0].m},
                             {p[1].r, p[1].g, p[1].b, p[1].m}};
      int most            = 0;
      for (int i = 0; i < 4; ++i) {
        const int diff = std::abs(c[0][i] - c[1][i]);
        most           = std::max(most, diff);
        d.mean += diff / (4 * n);
        d.means[0][i] += c[0][i] / n, d.means[1][i] += c[1][i] / n;
      }
      for (int k = 0; k < 2; ++k) squares[k] += c[k][1] * c[k][1] / n;
      d.over += (most > 2) / n;
      d.most = std::max(d.most, most);
    }
  for (int k = 0; k < 2; ++k)
    d.spread[k] =
        std::sqrt(std::max(0.0, squares[k] - d.means[k][1] * d.means[k][1]));
  return d;
}

ShaderPrograms *openGl(const ShaderInterface &si) {
  ShaderPrograms *programs = ShaderPrograms::of(si);
  return programs == &ShaderPrograms::cpu() ? nullptr : programs;
}

const TAffine kPlain(TTranslation(131, 87));
const TAffine kTurned(TTranslation(90, 60) * TRotation(30) * TScale(0.6));

Difference bothWays(const Case &c, const std::string &name) {
  const ShaderInterface si = interfaceOf(c.name);
  EXPECT_TRUE(si.isValid()) << c.name;
  EXPECT_TRUE(ShaderPrograms::cpu().handles(si));
  ShaderPrograms *gl = openGl(si);
  if (!gl) return Difference();
  TRaster32P a(260, 170), b(260, 170);
  a->clear(), b->clear();
  draw(*gl, c, a), draw(ShaderPrograms::cpu(), c, b);
  dump(a, c.name + "_" + name + "_gl"), dump(b, c.name + "_" + name + "_cpu");
  const Difference d = compare(a, b);
  std::cout << c.name << " " << name << ": " << d.over * 100
            << "% over 2, at most " << d.most << ", mean " << d.mean
            << "; means";
  for (int k = 0; k < 2; ++k) {
    std::cout << (k ? " |" : "");
    for (double m : d.means[k]) std::cout << " " << m;
    std::cout << " (" << d.spread[k] << ")";
  }
  std::cout << "\n";
  return d;
}

}  // namespace

// The same picture
TEST(ShaderPrograms, TheCpuDrawsWhatTheGpuDraws) {
  const Case cases[] = {
      // as many blades as were set, on every card (known issue 176)
      {"sunflare", {}, kPlain, 0},
      {"sunflare",
       {number("blades", 5), number("bias", -30), number("sharpness", 1)},
       kPlain,
       0},
      {"sunflare", {number("sharpness", 0)}, kPlain, 0},
      {"sunflare", {number("bias", 100)}, kPlain, 0},
      {"sunflare",
       {number("angle", 20), number("blades", 9), number("intensity", 3),
        number("bias", 100), number("sharpness", 1.5f)},
       kTurned,
       0},
      {"HSLBlendGPU", {}, kPlain, 2},
      {"HSLBlendGPU", {number("bhue", 0), number("balpha", .6f)}, kPlain, 2},
      {"HSLBlendGPU",
       {number("bsat", 0), number("blum", 0), number("bmask", 1)},
       kPlain,
       2},
      {"glitter", {number("threshold", 60)}, kPlain, 1},
      {"glitter", {number("halo", 12), number("angle", 10)}, kTurned, 1},
      {"radialblurGPU", {}, kPlain, 1},
      {"radialblurGPU",
       {number("center", 30, -20), number("radius", 40), number("blur", .1f)},
       kTurned,
       1},
      {"spinblurGPU", {}, kPlain, 1},
      {"spinblurGPU",
       {number("center", 30, -20), number("radius", 40), number("blur", 5)},
       kTurned,
       1},
  };
  const bool isIntel = nexttoonz_test::isIntelOnMac();
  int i              = 0;
  for (const Case &c : cases) {
    const std::string name = std::to_string(i++);
    SCOPED_TRACE(c.name + " " + name);
    const Difference d = bothWays(c, name);
    // (the turned one is at 1.2% with Intel's driver on macOS 12, 17 levels at
    // most)
    const bool isWider = isIntel && c.name == "spinblurGPU";
    EXPECT_LE(d.over, isWider ? 0.015 : 0.01);
    EXPECT_LE(d.mean, 0.25);
  }
}

// The generators' noise is each machine's own: a picture of the same kind,
// as bright and as varied
TEST(ShaderPrograms, TheNoisesAreOfTheSameKind) {
  for (const char *name : {"caustics", "fireball", "starsky", "wavy"}) {
    SCOPED_TRACE(name);
    const Difference d = bothWays(
        {name, {number("time", 12), number("brightness", 8)}, kPlain, 0}, "0");
    for (int c = 0; c < 4; ++c) EXPECT_NEAR(d.means[0][c], d.means[1][c], 20);
    EXPECT_NEAR(d.spread[0], d.spread[1], 20);
  }
}

// Nothing connected: OpenGL reads a texture that is not there
TEST(ShaderPrograms, WithoutTheInputs) {
  for (const char *name :
       {"HSLBlendGPU", "glitter", "radialblurGPU", "spinblurGPU"}) {
    const ShaderInterface si = interfaceOf(name);
    ShaderPrograms *gl       = openGl(si);
    if (!gl) GTEST_SKIP() << "no OpenGL shaders here";
    TRaster32P a(20, 20), b(20, 20);
    const Case c = {name, {}, kPlain, (int)si.inputPorts().size()};
    draw(*gl, c, a, false), draw(ShaderPrograms::cpu(), c, b, false);
    EXPECT_EQ(a->pixels(7)[7], b->pixels(7)[7])
        << name << " " << (int)a->pixels(7)[7].m << " "
        << (int)b->pixels(7)[7].m;
  }
}

// 16 bits a channel are 8 bits' picture, finer
TEST(ShaderPrograms, SixteenBits) {
  for (const char *name : {"sunflare", "glitter", "wavy"}) {
    const int inputs = std::string(name) == "glitter";
    TRaster32P a(120, 90);
    TRaster64P b(120, 90);
    draw(ShaderPrograms::cpu(), {name, {}, kPlain, inputs}, a);
    draw(ShaderPrograms::cpu(), {name, {}, kPlain, inputs}, b);
    for (int y = 0; y < 90; ++y)
      for (int x = 0; x < 120; ++x) {
        ASSERT_NEAR(a->pixels(y)[x].r, b->pixels(y)[x].r / 257.0, 0.51) << name;
        ASSERT_NEAR(a->pixels(y)[x].m, b->pixels(y)[x].m / 257.0, 0.51) << name;
      }
  }
}

// The vertex programs, where there is transform feedback to run them (not on
// macOS)
TEST(ShaderPrograms, TheSameBoxes) {
  int compared = 0;
  for (const char *name :
       {"HSLBlendGPU", "glitter", "radialblurGPU", "spinblurGPU"}) {
    SCOPED_TRACE(name);
    const ShaderInterface si = interfaceOf(name);
    const ShaderValues values =
        valuesOf(si, {number("center", 30, -20), number("radius", 25)});
    const size_t ports  = si.inputPorts().size();
    ShaderPrograms &cpu = ShaderPrograms::cpu();

    const TRectD output(-120, -40, 200, 160);
    std::vector<TRectD> rects(ports), glRects(ports);
    std::vector<TAffine> affines(ports), glAffines(ports);
    ASSERT_TRUE(cpu.inputs(si, values, output, kTurned, rects, affines));
    EXPECT_TRUE(rects[0].contains(output));

    TRectD box, glBox;
    const std::vector<TRectD> boxes(ports, output);
    if (si.bboxShader().isValid()) {
      ASSERT_TRUE(cpu.bbox(si, values, boxes, box));
      EXPECT_TRUE(box.contains(output));
      TRectD infinite;
      EXPECT_TRUE(cpu.bbox(si, values,
                           std::vector<TRectD>(ports, TConsts::infiniteRectD),
                           infinite));
      EXPECT_EQ(infinite, TConsts::infiniteRectD);
    }

    ShaderPrograms *gl = openGl(si);
    if (!gl || !gl->inputs(si, values, output, kTurned, glRects, glAffines))
      continue;
    ++compared;
    const auto near = [](const TRectD &a, const TRectD &b) {
      EXPECT_NEAR(a.x0, b.x0, 0.01);
      EXPECT_NEAR(a.y0, b.y0, 0.01);
      EXPECT_NEAR(a.x1, b.x1, 0.01);
      EXPECT_NEAR(a.y1, b.y1, 0.01);
    };
    for (size_t p = 0; p < ports; ++p) {
      near(rects[p], glRects[p]);
      EXPECT_NEAR(affines[p].a11, glAffines[p].a11, 1e-5);
      EXPECT_NEAR(affines[p].a12, glAffines[p].a12, 1e-5);
      EXPECT_NEAR(affines[p].a13, glAffines[p].a13, 1e-5);
    }
    if (si.bboxShader().isValid()) {
      ASSERT_TRUE(gl->bbox(si, values, boxes, glBox));
      near(box, glBox);
    }
  }
  std::cout << compared << " compared with OpenGL's\n";
}

// Run by hand (--gtest_also_run_disabled_tests): a frame of 1920 x 1080
TEST(ShaderPrograms, DISABLED_HowLong) {
  for (const char *name :
       {"caustics", "fireball", "starsky", "sunflare", "wavy", "HSLBlendGPU",
        "glitter", "radialblurGPU", "spinblurGPU"}) {
    const ShaderInterface si = interfaceOf(name);
    const Case c             = {
        name, {}, TTranslation(960, 540), (int)si.inputPorts().size()};
    for (ShaderPrograms *programs : {&ShaderPrograms::cpu(), openGl(si)}) {
      if (!programs) continue;
      TRaster32P out(1920, 1080);
      const auto start = std::chrono::steady_clock::now();
      draw(*programs, c, out);
      const std::chrono::duration<double, std::milli> time =
          std::chrono::steady_clock::now() - start;
      std::cout << name
                << (programs == &ShaderPrograms::cpu() ? ", CPU: "
                                                       : ", OpenGL: ")
                << (int)time.count() << " ms\n";
    }
  }
}
