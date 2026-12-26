// The shader fxs that come with NextToonz (stuff/library/shaders), drawn on
// the CPU: step 9 of doc/nexttoonz_phase3_canvas.md.
//
// Each program is its GLSL file (stuff/library/shaders/programs) written
// again, in floats as there and with the same names. A change to one is a
// change to both; tests/unit/toonzlib_gl/test_shader_programs.cpp compares
// their pictures, and the engine tests the golden frames (Mesa's OpenGL) with
// these. The generators' noise, fract(sin(n) * 43758.5), is the last bits of a
// sine: the CPU agrees with Mesa on nearly all of it, but graphics cards have
// sines of their own, so there those pictures (caustics, fireball, star sky,
// wavy) are of the same kind but not the same.

#include "stdfx/shaderprograms.h"

#include "tpixelutils.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <thread>

namespace {

//****************************************************************************
//    What of GLSL the programs use
//****************************************************************************

struct vec2 {
  float x = 0, y = 0;
  vec2() {}
  vec2(float x, float y) : x(x), y(y) {}
};
inline vec2 operator+(vec2 a, vec2 b) { return vec2(a.x + b.x, a.y + b.y); }
inline vec2 operator-(vec2 a, vec2 b) { return vec2(a.x - b.x, a.y - b.y); }
inline vec2 operator*(float k, vec2 a) { return vec2(k * a.x, k * a.y); }
inline vec2 operator+(vec2 a, float k) { return vec2(a.x + k, a.y + k); }
inline float length(vec2 a) { return std::sqrt(a.x * a.x + a.y * a.y); }

struct vec3 {
  float x = 0, y = 0, z = 0;
  vec3() {}
  explicit vec3(float k) : x(k), y(k), z(k) {}
  vec3(float x, float y, float z) : x(x), y(y), z(z) {}
};
inline vec3 operator+(vec3 a, vec3 b) {
  return vec3(a.x + b.x, a.y + b.y, a.z + b.z);
}
inline vec3 operator-(vec3 a, vec3 b) {
  return vec3(a.x - b.x, a.y - b.y, a.z - b.z);
}
inline vec3 operator*(float k, vec3 a) {
  return vec3(k * a.x, k * a.y, k * a.z);
}

struct vec4 {
  float r = 0, g = 0, b = 0, a = 0;
  vec4() {}
  vec4(float r, float g, float b, float a) : r(r), g(g), b(b), a(a) {}
  vec4(vec3 c, float a) : r(c.x), g(c.y), b(c.z), a(a) {}
  vec3 rgb() const { return vec3(r, g, b); }
};
inline vec4 operator+(vec4 p, vec4 q) {
  return vec4(p.r + q.r, p.g + q.g, p.b + q.b, p.a + q.a);
}
inline vec4 operator*(float k, vec4 p) {
  return vec4(k * p.r, k * p.g, k * p.b, k * p.a);
}

inline float fract(float x) { return x - std::floor(x); }
inline float mod(float x, float y) { return x - y * std::floor(x / y); }
inline float mix(float a, float b, float t) { return a * (1.0f - t) + b * t; }
inline vec3 mix(vec3 a, vec3 b, float t) { return (1.0f - t) * a + t * b; }
inline vec4 mix(vec4 a, vec4 b, float t) { return (1.0f - t) * a + t * b; }
// (0 for not-a-number)
inline float clamp(float x, float lo, float hi) {
  return x > lo ? std::min(x, hi) : lo;
}
inline float smoothstep(float e0, float e1, float x) {
  const float t = clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
inline float radians(float degrees) { return degrees * (float)(M_PI / 180.0); }
// The noises' interpolation between the cells' corners
inline float smooth(float f) { return f * f * (3.0f - 2.0f * f); }

const float pi_twice = 6.283185307f;

// A mat3 of an affine, for points and for directions
struct mat3 {
  float a11 = 1, a12 = 0, a13 = 0, a21 = 0, a22 = 1, a23 = 0;
  mat3() {}
  mat3(const TAffine &a)
      : a11((float)a.a11)
      , a12((float)a.a12)
      , a13((float)a.a13)
      , a21((float)a.a21)
      , a22((float)a.a22)
      , a23((float)a.a23) {}
  vec2 point(vec2 p) const {
    return vec2(a11 * p.x + a12 * p.y + a13, a21 * p.x + a22 * p.y + a23);
  }
  vec2 direction(vec2 p) const {
    return vec2(a11 * p.x + a12 * p.y, a21 * p.x + a22 * p.y);
  }
  float scale() const { return std::sqrt(std::abs(a11 * a22 - a12 * a21)); }
};

//****************************************************************************
//    Pixels
//****************************************************************************

// An input's picture: sampler2D with the nearest pixel and the edge's beyond
// it, looked up in pixels (outputToPixels is its outputToInput times the
// picture's size).
class Sampler {
  TRaster32P m_ras32;
  TRaster64P m_ras64;
  TRasterP m_ras;
  int m_lx = 0, m_ly = 0, m_wrap = 0;
  const TPixel32 *m_pix32 = nullptr;
  const TPixel64 *m_pix64 = nullptr;

public:
  mat3 m_outputToPixels;

  explicit Sampler(const ShaderInput &input)
      : m_ras32(input.raster), m_ras64(input.raster), m_ras(input.raster) {
    if (!m_ras32 && !m_ras64) return;
    m_ras->lock();
    m_lx   = m_ras->getLx();
    m_ly   = m_ras->getLy();
    m_wrap = m_ras->getWrap();
    if (m_ras32)
      m_pix32 = m_ras32->pixels();
    else
      m_pix64 = m_ras64->pixels();
    m_outputToPixels = mat3(TScale(m_lx, m_ly) * input.outputToInput);
  }
  ~Sampler() {
    if (m_pix32 || m_pix64) m_ras->unlock();
  }
  Sampler(const Sampler &)            = delete;
  Sampler &operator=(const Sampler &) = delete;

  int lx() const { return m_lx; }
  int ly() const { return m_ly; }
  // The most a channel can be
  float full() const { return m_pix64 ? 65535.0f : 255.0f; }

  // -1 without a picture
  int index(vec2 p) const {
    if (m_lx <= 0 || m_ly <= 0) return -1;
    const int x = p.x > 0 ? (int)std::min(p.x, (float)(m_lx - 1)) : 0;
    const int y = p.y > 0 ? (int)std::min(p.y, (float)(m_ly - 1)) : 0;
    return y * m_wrap + x;
  }

  struct Sum {
    std::uint64_t r = 0, g = 0, b = 0, m = 0;
  };
  void add(Sum &sum, vec2 p) const {
    const int i = index(p);
    if (i < 0) {
      sum.m += 255;
    } else if (m_pix32) {
      const TPixel32 &pix = m_pix32[i];
      sum.r += pix.r, sum.g += pix.g, sum.b += pix.b, sum.m += pix.m;
    } else {
      const TPixel64 &pix = m_pix64[i];
      sum.r += pix.r, sum.g += pix.g, sum.b += pix.b, sum.m += pix.m;
    }
  }
  vec4 color(const Sum &sum, int count) const {
    const float k = 1.0f / (full() * (float)count);
    return vec4((float)sum.r * k, (float)sum.g * k, (float)sum.b * k,
                (float)sum.m * k);
  }
  vec4 at(vec2 p) const {
    Sum sum;
    add(sum, p);
    return color(sum, 1);
  }
  vec4 at(int x, int y) const { return at(vec2(x + 0.5f, y + 0.5f)); }
};

template <class PIXEL>
inline PIXEL toPixel(const vec4 &c) {
  const float full = (float)PIXEL::maxChannelValue;
  typedef typename PIXEL::Channel Channel;
  return PIXEL((Channel)(clamp(c.r, 0, 1) * full + 0.5f),
               (Channel)(clamp(c.g, 0, 1) * full + 0.5f),
               (Channel)(clamp(c.b, 0, 1) * full + 0.5f),
               (Channel)(clamp(c.a, 0, 1) * full + 0.5f));
}

// The rows 0 to ly, on the machine's cores
void forRows(int ly, const std::function<void(int)> &row) {
  const int threads =
      std::min(ly / 16, std::max(1, (int)std::thread::hardware_concurrency()));
  if (threads < 2) {
    for (int y = 0; y < ly; ++y) row(y);
    return;
  }
  // every threads-th row: the costly ones are together
  std::vector<std::thread> workers;
  for (int t = 0; t < threads; ++t)
    workers.emplace_back([=, &row] {
      for (int y = t; y < ly; y += threads) row(y);
    });
  for (std::thread &worker : workers) worker.join();
}

template <class PIXEL, class PROGRAM>
void fill(const TRasterPT<PIXEL> &out, const PROGRAM &program) {
  out->lock();
  forRows(out->getLy(), [&](int y) {
    PIXEL *pix = out->pixels(y);
    for (int x = 0; x < out->getLx(); ++x)
      pix[x] = toPixel<PIXEL>(program(vec2(x + 0.5f, y + 0.5f)));
  });
  out->unlock();
}

//****************************************************************************
//    The programs
//****************************************************************************

// What a program is given
struct Uniforms {
  const ShaderValues &values;
  TAffine worldToOutput;
  TAffine outputToWorld;
  const std::vector<ShaderInput> *inputs = nullptr;

  Uniforms(const ShaderValues &values, const TAffine &worldToOutput)
      : values(values)
      , worldToOutput(worldToOutput)
      , outputToWorld(worldToOutput.inv()) {}

  const ShaderValue &operator[](const char *name) const {
    static const ShaderValue none;
    for (const ShaderValue &value : values)
      if (value.name == name) return value;
    return none;
  }
  float number(const char *name) const { return (*this)[name].v[0]; }
  int integer(const char *name) const { return (*this)[name].i; }
  bool flag(const char *name) const { return (*this)[name].i != 0; }
  vec2 point(const char *name) const {
    const ShaderValue &value = (*this)[name];
    return vec2(value.v[0], value.v[1]);
  }
  vec4 color(const char *name) const {
    const ShaderValue &value = (*this)[name];
    return vec4(value.v[0], value.v[1], value.v[2], value.v[3]);
  }
};

typedef std::function<vec4(vec2 fragCoord)> Fragment;

inline vec4 premultiplied(vec4 c) { return vec4(c.a * c.rgb(), c.a); }

//------------------------------------------------------------------------------
// caustics.frag

struct Caustics {
  mat3 outputToWorld;
  vec4 color;
  float time;

  float corner(float n) const {
    return 2.0f *
           std::abs(fract(fract(1e5f * std::sin(n)) + time * .03f) - 0.5f);
  }
  float noise(vec2 p) const {
    const float v  = std::floor(p.x) + std::floor(p.y) * 1e3f;
    const float fx = smooth(fract(p.x)), fy = smooth(fract(p.y));
    return mix(
        mix(corner(v * 1e-2f), corner((v + 1.f) * 1e-2f), fx),
        mix(corner((v + 1e3f) * 1e-2f), corner((v + 1e3f + 1.f) * 1e-2f), fx),
        fy);
  }
  float buildColor(vec2 p) const {
    p = p + noise(p);
    return 1.0f - std::pow(std::abs(noise(p) - 0.5f), 0.75f) * 1.7f;
  }
  vec4 operator()(vec2 fragCoord) const {
    const float SPEED = .15f;
    const vec2 p      = outputToWorld.point(fragCoord);
    const float c1    = buildColor(.03f * p + time * SPEED);
    const float c2    = buildColor(.03f * p + -time * SPEED);
    const float c3    = buildColor(.02f * p + -time * SPEED);
    const float c4    = buildColor(.02f * p + time * SPEED);
    const float cf    = std::pow(c1 * c2 * c3 * c4 + 0.5f, 6.f);
    return premultiplied(vec4(vec3(cf), 0.0f) + color);
  }
};

Fragment caustics(const Uniforms &u) {
  Caustics program;
  program.outputToWorld = mat3(u.outputToWorld);
  program.color         = u.color("color");
  program.time          = u.number("time");
  return program;
}

//------------------------------------------------------------------------------
// fireball.frag

struct Fireball {
  mat3 outputToWorld;
  vec4 col1, col2;
  float detail, time;

  static float corner(float n) { return fract(std::sin(n * 1e-3f) * 1e5f); }
  static float layer(float x0, float x1, float y0, float y1, float z, float fx,
                     float fy) {
    return mix(mix(corner(x0 + y0 + z), corner(x1 + y0 + z), fx),
               mix(corner(x0 + y1 + z), corner(x1 + y1 + z), fx), fy);
  }
  static float snoise(vec3 uv, float res) {
    uv             = res * uv;
    const float x0 = std::floor(mod(uv.x, res));
    const float y0 = std::floor(mod(uv.y, res)) * 1e2f;
    const float z0 = std::floor(mod(uv.z, res)) * 1e4f;
    const float x1 = std::floor(mod(uv.x + 1.f, res));
    const float y1 = std::floor(mod(uv.y + 1.f, res)) * 1e2f;
    const float z1 = std::floor(mod(uv.z + 1.f, res)) * 1e4f;
    const float fx = smooth(fract(uv.x)), fy = smooth(fract(uv.y));
    const float r0 = layer(x0, x1, y0, y1, z0, fx, fy);
    const float r1 = layer(x0, x1, y0, y1, z1, fx, fy);
    return 2.0f * mix(r0, r1, smooth(fract(uv.z))) - 1.0f;
  }
  vec4 operator()(vec2 fragCoord) const {
    const vec2 p = .002f * outputToWorld.point(fragCoord);

    float value = 3.0f * (1.0f - 2.0f * length(p));
    const vec3 coord(std::atan2(p.y, p.x) / pi_twice, length(p) * 0.4f, 0.0f);
    const vec3 timed(0.0f, -time * .02f, time * .01f);
    for (int i = 1; i <= 7; i++) {
      const float power = (float)(1 << i);
      value += 1.5f * snoise(coord + timed, power * detail) / power;
    }
    value = std::max(value, 0.f);

    vec4 color = mix(col1, col2, value / 3.0f);
    color.a *= smoothstep(0.0f, 1.0f, value);
    return premultiplied(color);
  }
};

Fragment fireball(const Uniforms &u) {
  Fireball program;
  program.outputToWorld = mat3(u.outputToWorld);
  const vec4 color1 = u.color("color1"), color2 = u.color("color2");
  program.col1   = color1.a * color1;
  program.col2   = color2.a * color2;
  program.detail = u.number("detail");
  program.time   = u.number("time");
  return program;
}

//------------------------------------------------------------------------------
// starsky.frag

struct StarSky {
  mat3 outputToWorld;
  vec4 color;
  float time, brightness;

  static float hash(float n) { return fract(std::sin(n) * 43758.5453f); }
  static float rand(vec2 co) { return hash(co.x * 12.9898f + co.y * 78.233f); }
  static float noise(vec2 x) {
    const float n  = std::floor(x.x) + std::floor(x.y) * 57.0f;
    const float fx = smooth(fract(x.x)), fy = smooth(fract(x.y));
    return mix(mix(hash(n + 0.0f), hash(n + 1.0f), fx),
               mix(hash(n + 57.0f), hash(n + 58.0f), fx), fy);
  }
  vec3 cloud(vec2 p) const {
    float f = 0.0f;
    f += 0.50000f * noise(1.0f * 10.0f * p);
    f += 0.25000f * noise(2.0f * 10.0f * p);
    f += 0.12500f * noise(4.0f * 10.0f * p);
    f += 0.06250f * noise(8.0f * 10.0f * p);
    f *= f;
    return (color.a * f * .6f) * color.rgb();
  }
  vec4 operator()(vec2 fragCoord) const {
    const float SPEED = 0.01f;
    const vec2 pos    = .01f * outputToWorld.point(fragCoord);

    const vec3 background = cloud(pos);

    // the cells of the stars: see the GLSL file
    const float x = length(pos);
    const vec2 p =
        40.0f * vec2(x, std::floor(x + 1.0f) * std::atan2(pos.y, pos.x) +
                            hash(std::floor(40.0f * x)));
    const vec2 uv(2.0f * fract(p.x) - 1.0f, 2.0f * fract(p.y) - 1.0f);

    const float cellValue =
        std::abs(2.0f * fract(rand(vec2(std::floor(p.x), std::floor(p.y))) +
                              SPEED * time) -
                 1.0f);
    const float cellBrightness =
        clamp((cellValue - 0.9f) * brightness * 10.0f, 0.0f, 1.0f);
    const float star =
        clamp((1.0f - 2.0f * length(uv)) * cellBrightness, 0.0f, 1.0f);
    return vec4(background + vec3(star), 1.0f);
  }
};

Fragment starsky(const Uniforms &u) {
  StarSky program;
  program.outputToWorld = mat3(u.outputToWorld);
  program.color         = u.color("color");
  program.time          = u.number("time");
  program.brightness    = u.number("brightness");
  return program;
}

//------------------------------------------------------------------------------
// sunflare.frag

Fragment sunflare(const Uniforms &u) {
  const mat3 outputToWorld(u.outputToWorld);
  const vec4 color      = premultiplied(u.color("color"));
  const float blades    = (float)u.integer("blades");
  const float intensity = u.number("intensity");
  const float angle     = radians(u.number("angle"));
  const float bias      = .01f * u.number("bias");
  const float sharpness = u.number("sharpness");

  return [=](vec2 fragCoord) {
    const vec2 p  = .03f * outputToWorld.point(fragCoord);
    const float a = std::atan2(p.y, p.x) - angle;
    // GLSL leaves the power of a negative number open. As in Mesa, no blade
    // there; AMD's cards take the positive one's, which doubles the blades
    // (known issue 176).
    const float s     = std::sin(a * blades) + bias;
    const float power = s < 0.0f ? 0.0f : std::pow(s, sharpness);
    const float blade = intensity * clamp(power, 0.0f, 1.0f);
    return ((1.0f + blade) / length(p)) * color;
  };
}

//------------------------------------------------------------------------------
// wavy.frag

struct Wavy {
  mat3 outputToWorld;
  vec4 col1, col2;
  float time;

  static vec2 distort(vec2 p) {
    const float theta  = std::atan2(p.y, p.x);
    const float radius = std::pow(length(p), 1.3f);
    return vec2(0.5f * (radius * std::cos(theta) + 1.0f),
                0.5f * (radius * std::sin(theta) + 1.0f));
  }
  static float hash(float n) { return fract(std::sin(n) * 43758.5453f); }
  static float noise(vec3 x) {
    const float n =
        std::floor(x.x) + std::floor(x.y) * 57.0f + std::floor(x.z) * 43.0f;
    const float fx = smooth(fract(x.x)), fy = smooth(fract(x.y));
    const float r1 = mix(mix(hash(n + 0.0f), hash(n + 1.0f), fx),
                         mix(hash(n + 57.0f), hash(n + 58.0f), fx), fy);
    const float r2 = mix(mix(hash(n + 43.0f), hash(n + 44.0f), fx),
                         mix(hash(n + 100.0f), hash(n + 101.0f), fx), fy);
    return mix(r1, r2, smooth(fract(x.z)));
  }
  vec4 operator()(vec2 fragCoord) const {
    const vec2 position = .01f * outputToWorld.point(fragCoord);

    const float off =
        noise(vec3(position.x + time, position.y + time, position.x + time));
    const vec2 q = distort(position + off);
    // the length of pattern(), in the four of c
    const float c = length(
        vec2(mod(q.x + q.x + q.y, 2.f) - 1.f, mod(q.y + q.x + q.y, 2.f) - 1.f));
    const float coeff1 = distort(vec2(c, c)).x - off, coeff2 = std::cos(c);
    return (1.0f / (coeff1 + coeff2)) * (coeff1 * col1 + coeff2 * col2);
  }
};

Fragment wavy(const Uniforms &u) {
  Wavy program;
  program.outputToWorld = mat3(u.outputToWorld);
  program.col1          = premultiplied(u.color("color1"));
  program.col2          = premultiplied(u.color("color2"));
  program.time          = u.number("time");
  return program;
}

//------------------------------------------------------------------------------
// HSLBlendGPU.frag

inline float minv3(vec3 c) { return std::min(std::min(c.x, c.y), c.z); }
inline float maxv3(vec3 c) { return std::max(std::max(c.x, c.y), c.z); }
inline float lumv3(vec3 c) { return 0.30f * c.x + 0.59f * c.y + 0.11f * c.z; }

vec3 clipColor(vec3 color) {
  const float lum    = lumv3(color);
  const float mincol = minv3(color);
  const float maxcol = maxv3(color);
  if (mincol < 0.0f)
    color = vec3(lum) + (lum / (lum - mincol)) * (color - vec3(lum));
  if (maxcol > 1.0f)
    color = vec3(lum) + ((1.0f - lum) / (maxcol - lum)) * (color - vec3(lum));
  return color;
}

vec3 setLumSat(vec3 cbase, vec3 csat, vec3 clum) {
  const float minbase = minv3(cbase);
  const float sbase   = maxv3(cbase) - minbase;
  const float ssat    = maxv3(csat) - minv3(csat);
  vec3 color;
  if (sbase > 0.0f) color = (ssat / sbase) * (cbase - vec3(minbase));
  return clipColor(color + vec3(lumv3(clum) - lumv3(color)));
}

Fragment hslBlend(const Uniforms &u) {
  auto fg         = std::make_shared<Sampler>((*u.inputs)[0]);
  auto bg         = std::make_shared<Sampler>((*u.inputs)[1]);
  const bool bhue = u.flag("bhue"), bsat = u.flag("bsat"),
             blum = u.flag("blum"), bmask = u.flag("bmask");
  const float balpha = u.number("balpha");

  return [=](vec2 fragCoord) {
    const vec4 fg_frag = fg->at(fg->m_outputToPixels.point(fragCoord));
    const vec4 bg_frag = bg->at(bg->m_outputToPixels.point(fragCoord));
    vec3 fg_pix, bg_pix;
    if (fg_frag.a > 0.0f) fg_pix = (1.0f / fg_frag.a) * fg_frag.rgb();
    if (bg_frag.a > 0.0f) bg_pix = (1.0f / bg_frag.a) * bg_frag.rgb();

    const float fg_alpha = fg_frag.a * balpha;
    const float bg_alpha = bg_frag.a;
    const float alpha =
        bmask ? bg_alpha : bg_alpha + fg_alpha * (1.0f - bg_alpha);
    if (!(alpha > 0.0f)) return vec4();

    const vec3 o_pix = setLumSat(bhue ? fg_pix : bg_pix, bsat ? fg_pix : bg_pix,
                                 blum ? fg_pix : bg_pix);
    const vec3 b_pix = bmask ? vec3() : fg_pix;
    return vec4((bg_alpha * (1.0f - fg_alpha)) * bg_pix +
                    fg_alpha * mix(b_pix, o_pix, bg_alpha),
                alpha);
  };
}

//------------------------------------------------------------------------------
// glitter.frag

struct Glitter {
  std::shared_ptr<Sampler> input;
  std::vector<vec4> light;  // lightValue() of each pixel of the input
  vec2 transf[2];
  float stepsCount, halo, brightness;

  float rayWeight(float s) const {
    s /= halo;
    return clamp(1.0f - s * s, 0.0f, 1.0f);
  }
  vec4 lightValue(vec2 p) const {
    const int lx = input->lx(), ly = input->ly();
    if (light.empty()) return vec4();
    const int x = p.x > 0 ? (int)std::min(p.x, (float)(lx - 1)) : 0;
    const int y = p.y > 0 ? (int)std::min(p.y, (float)(ly - 1)) : 0;
    return light[(size_t)y * lx + x];
  }
  bool filterLine(vec4 &col, vec2 p, vec2 dx, float s_y) const {
    const float rw = rayWeight(s_y);
    if (rw == 0.0f) return false;

    float dw = std::max(1.0f - s_y / stepsCount, 0.0f);
    col      = col + (dw * rw) * lightValue(p);
    for (float s_x = 1.0f; s_x < stepsCount; s_x += 1.0f) {
      dw = std::max(1.0f - length(vec2(s_x, s_y)) / stepsCount, 0.0f);
      if (dw == 0.0f) break;  // farther ones are 0 too
      col = col +
            (rw * dw) * (lightValue(p + s_x * dx) + lightValue(p - s_x * dx));
    }
    return true;
  }
  vec4 operator()(vec2 fragCoord) const {
    const vec2 texCoord = input->m_outputToPixels.point(fragCoord);
    vec4 addCol;
    // the lines in the 2 orthogonal directions
    for (int d = 0; d < 2; ++d) {
      const vec2 along = transf[d], across = transf[1 - d];
      filterLine(addCol, texCoord, along, 0.0f);
      for (float s = 1.0f; s < stepsCount; s += 1.0f) {
        if (!filterLine(addCol, texCoord + s * across, along, s)) break;
        filterLine(addCol, texCoord - s * across, along, s);
      }
    }
    const float weight = stepsCount * 4.0f;
    return input->at(texCoord) + (brightness / weight) * addCol;
  }
};

Fragment glitter(const Uniforms &u) {
  auto program   = std::make_shared<Glitter>();
  program->input = std::make_shared<Sampler>((*u.inputs)[0]);

  const mat3 worldToOutput(u.worldToOutput);
  const float radius  = u.number("radius");
  program->stepsCount = std::ceil(4.0f * radius * worldToOutput.scale());
  program->halo       = 0.01f * (u.number("halo") + 1.0f) * program->stepsCount;
  program->brightness = u.number("brightness");

  const float angle = radians(u.number("angle"));
  const float step  = radius / program->stepsCount;
  const float cos_ = std::cos(angle), sin_ = std::sin(angle);
  const vec2 axes[] = {step * vec2(cos_, sin_), step * vec2(-sin_, cos_)};
  for (int d = 0; d < 2; ++d)
    program->transf[d] = program->input->m_outputToPixels.direction(
        worldToOutput.direction(axes[d]));

  const float threshold = 1.0f - 0.01f * u.number("threshold");
  const Sampler &input  = *program->input;
  program->light.resize((size_t)input.lx() * input.ly());
  for (int y = 0; y < input.ly(); ++y)
    for (int x = 0; x < input.lx(); ++x) {
      const vec4 col = input.at(x, y);
      const float l =
          0.298980712f * col.r + 0.587036132f * col.g + 0.113983154f * col.b;
      program->light[(size_t)y * input.lx() + x] =
          smoothstep(threshold, 1.0f, l) * col;
    }
  return [program](vec2 fragCoord) { return (*program)(fragCoord); };
}

//------------------------------------------------------------------------------
// radialblurGPU.frag, spinblurGPU.frag

// Not more samples than this: to prevent freezes
inline int samplesCount(float pixels) {
  return (int)clamp(std::ceil(pixels * 4.0f), 1.0f, 2000.0f);
}

Fragment radialBlur(const Uniforms &u) {
  auto input = std::make_shared<Sampler>((*u.inputs)[0]);
  const mat3 worldToOutput(u.worldToOutput);
  const vec2 center = worldToOutput.point(u.point("center"));
  const float rad  = worldToOutput.scale() * std::max(u.number("radius"), 0.0f);
  const float blur = u.number("blur");

  return [=](vec2 fragCoord) {
    const vec2 v        = fragCoord - center;
    const float vLength = length(v);
    const float b       = blur * std::max(vLength - rad, 0.0f);
    const int samples   = samplesCount(b);
    const float step    = b / (float)samples;

    const vec2 texPos = input->m_outputToPixels.point(fragCoord);
    const vec2 vStep  = input->m_outputToPixels.direction(
        (step / std::max(vLength, 0.01f)) * v);
    Sampler::Sum sum;
    input->add(sum, texPos);
    for (int s = 1; s < samples; ++s) {
      input->add(sum, texPos + (float)s * vStep);
      input->add(sum, texPos - (float)s * vStep);
    }
    return input->color(sum, 2 * samples - 1);
  };
}

Fragment spinBlur(const Uniforms &u) {
  auto input = std::make_shared<Sampler>((*u.inputs)[0]);
  const mat3 worldToOutput(u.worldToOutput);
  const vec2 center = worldToOutput.point(u.point("center"));
  const float rad  = worldToOutput.scale() * std::max(u.number("radius"), 0.0f);
  const float blur = radians(std::max(u.number("blur"), 0.0f));

  return [=](vec2 fragCoord) {
    const vec2 v         = fragCoord - center;
    const float distance = length(v);
    const float blurLen  = blur * std::max(distance - rad, 0.0f);
    const int samples    = samplesCount(blurLen);
    const float step     = blurLen / std::max(distance, 0.01f) / (float)samples;
    const float c = std::cos(step), s = std::sin(step);

    Sampler::Sum sum;
    input->add(sum, input->m_outputToPixels.point(fragCoord));
    vec2 v0 = v, v1 = v;
    for (int i = 1; i < samples; ++i) {
      v0 = vec2(c * v0.x - s * v0.y, s * v0.x + c * v0.y);
      v1 = vec2(c * v1.x + s * v1.y, -s * v1.x + c * v1.y);
      input->add(sum, input->m_outputToPixels.point(center + v0));
      input->add(sum, input->m_outputToPixels.point(center + v1));
    }
    return input->color(sum, 2 * samples - 1);
  };
}

//****************************************************************************
//    The boxes: the vertex programs, for the bounding box in the world and
//    for the input's rect in the output
//****************************************************************************

typedef TRectD (*Box)(const TRectD &rect, const Uniforms &u);

void addPoint(TRectD &rect, const TPointD &p) {
  rect.x0 = std::min(rect.x0, p.x), rect.y0 = std::min(rect.y0, p.y);
  rect.x1 = std::max(rect.x1, p.x), rect.y1 = std::max(rect.y1, p.y);
}

double scaleOf(const TAffine &aff) { return std::sqrt(std::abs(aff.det())); }

TRectD sameBox(const TRectD &rect, const Uniforms &) { return rect; }

TRectD glitterBox(const TRectD &rect, const Uniforms &u) {
  const double rad = u.number("radius") * scaleOf(u.worldToOutput);
  return TRectD(rect.x0 - rad, rect.y0 - rad, rect.x1 + rad, rect.y1 + rad);
}

// The center, and the radius nothing is blurred in, in the output
struct Blur {
  TPointD center;
  double radius, blur;
  Blur(const Uniforms &u)
      : center(u.worldToOutput *
               TPointD(u.point("center").x, u.point("center").y))
      , radius(scaleOf(u.worldToOutput) * std::max(u.number("radius"), 0.0f))
      , blur(u.number("blur")) {}
};

TRectD radialBox(const TRectD &rect, const Uniforms &u) {
  const Blur blur(u);
  TRectD box = rect;
  for (const TPointD &p :
       {rect.getP00(), rect.getP01(), rect.getP10(), rect.getP11()}) {
    TPointD v           = p - blur.center;
    const double length = norm(v);
    v                   = (blur.blur * std::max(length - blur.radius, 0.0) /
                           std::max(length, 0.01)) *
                          v;
    addPoint(box, p - v);
    addPoint(box, p + v);
  }
  return box;
}

TRectD spinBox(const TRectD &rect, const Uniforms &u) {
  const Blur blur(u);
  const auto positive = [](double angle) {
    return angle - 2 * M_PI * std::floor(angle / (2 * M_PI));
  };
  TRectD box = rect;
  for (const TPointD &p :
       {rect.getP00(), rect.getP01(), rect.getP10(), rect.getP11()}) {
    const TPointD v       = p - blur.center;
    const double distance = norm(v);
    const double angle    = std::atan2(v.y, v.x);
    // the length of the arc to either side, as an angle
    const double arc  = std::max(blur.blur, 0.0) * (M_PI / 180) *
                        std::max(distance - blur.radius, 0.0) /
                        std::max(distance, 0.01);
    const double from = angle - arc, to = angle + arc;
    addPoint(box,
             blur.center + distance * TPointD(std::cos(from), std::sin(from)));
    addPoint(box, blur.center + distance * TPointD(std::cos(to), std::sin(to)));
    // the arc's extremes, where it goes through them
    const TPointD axes[] = {TPointD(1, 0), TPointD(0, 1), TPointD(-1, 0),
                            TPointD(0, -1)};
    for (int q = 0; q < 4; ++q)
      if (positive(q * M_PI_2 - from) < 2 * arc)
        addPoint(box, blur.center + distance * axes[q]);
  }
  return box;
}

//****************************************************************************

struct Program {
  const char *name;
  Fragment (*fragment)(const Uniforms &u);
  int ports;
  Box box;
};

const Program programs[] = {
    {"SHADER_caustics", caustics, 0, nullptr},
    {"SHADER_fireball", fireball, 0, nullptr},
    {"SHADER_starsky", starsky, 0, nullptr},
    {"SHADER_sunflare", sunflare, 0, nullptr},
    {"SHADER_wavy", wavy, 0, nullptr},
    {"SHADER_HSLBlendGPU", hslBlend, 2, sameBox},
    {"SHADER_glitter", glitter, 1, glitterBox},
    {"SHADER_radialblurGPU", radialBlur, 1, radialBox},
    {"SHADER_spinblurGPU", spinBlur, 1, spinBox},
};

const Program *programOf(const ShaderInterface &si) {
  for (const Program &program : programs)
    if (si.mainShader().m_name == program.name &&
        si.inputPorts().size() == (size_t)program.ports)
      return &program;
  return nullptr;
}

class CpuPrograms final : public ShaderPrograms {
public:
  bool handles(const ShaderInterface &si) override {
    return programOf(si) != nullptr;
  }

  bool bbox(const ShaderInterface &si, const ShaderValues &values,
            const std::vector<TRectD> &inputs, TRectD &bbox) override {
    const Program *program = programOf(si);
    if (!program || !program->box || inputs.empty()) return false;
    bbox = inputs[0];
    if (bbox != TConsts::infiniteRectD)
      bbox = program->box(bbox, Uniforms(values, TAffine()));
    return true;
  }

  bool inputs(const ShaderInterface &si, const ShaderValues &values,
              const TRectD &output, const TAffine &worldToOutput,
              std::vector<TRectD> &rects,
              std::vector<TAffine> &worldToInput) override {
    const Program *program = programOf(si);
    if (!program || !program->box) return false;
    const TRectD box = program->box(output, Uniforms(values, worldToOutput));
    std::fill(rects.begin(), rects.end(), box);
    std::fill(worldToInput.begin(), worldToInput.end(), worldToOutput);
    return true;
  }

  void draw(const ShaderInterface &si, const ShaderValues &values,
            const TAffine &worldToOutput,
            const std::vector<ShaderInput> &inputs, int /*bpp*/,
            const TRasterP &out) override {
    const Program *program = programOf(si);
    if (!program) return;
    Uniforms uniforms(values, worldToOutput);
    uniforms.inputs         = &inputs;
    const Fragment fragment = program->fragment(uniforms);
    if (TRaster32P ras32 = out)
      fill<TPixel32>(ras32, fragment);
    else if (TRaster64P ras64 = out)
      fill<TPixel64>(ras64, fragment);
  }
};

}  // namespace

ShaderPrograms &ShaderPrograms::cpu() {
  static CpuPrograms thePrograms;
  return thePrograms;
}
