#pragma once

#ifndef STDFX_QTLIKE_H
#define STDFX_QTLIKE_H

// Private to stdfx: the few Qt value types some effects computed with, copied
// with Qt 5.15's semantics so that taking Qt out of stdfx (step 19d of
// doc/nexttoonz_core_noqt.md) leaves every pixel as it was.
//
// Each type keeps the Qt class's name (without the Q), its member names and
// its arithmetic: QVector2D and QVector3D compute in float, take float
// arguments and use a double path for length() and normalized(); QTransform
// keeps its type classification, which decides how it multiplies, maps and
// inverts; QPointF compares fuzzily. Only what the effects use is here, and
// QTransform never becomes projective through these operations, so its
// projective paths are left out.
//
// tests/unit/fx/test_qtlike.cpp checks every operation against Qt itself, bit for
// bit, in the build that has Qt. Change nothing here without running it.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace qtlike {

// qglobal.h
inline bool fuzzyIsNull(double d) { return std::abs(d) <= 0.000000000001; }
inline bool fuzzyIsNull(float f) { return std::abs(f) <= 0.00001f; }
inline bool fuzzyCompare(double p1, double p2) {
  return (std::abs(p1 - p2) * 1000000000000. <=
          std::min(std::abs(p1), std::abs(p2)));
}
// true for +0 and -0 only
inline bool isNull(double d) { return d == 0.0; }

// The sine and the cosine of one angle, as Qt's library gets them. GCC, which
// the Linux distributions build Qt with, turns the pair into one sincos()
// call; Clang calls sin() and cos(). In older glibcs (2.35, Ubuntu 22.04) the
// two ways differ in the last bit for about one angle in a thousand on a CPU
// with FMA: there sin() and cos() have an FMA version and sincos() has none.
inline void sinCos(double a, double &sina, double &cosa) {
#ifdef __GLIBC__
  ::sincos(a, &sina, &cosa);
#else
  sina = std::sin(a);
  cosa = std::cos(a);
#endif
}

// qnamespace.h (the values are used as indices)
enum Corner {
  TopLeftCorner     = 0x00000,
  TopRightCorner    = 0x00001,
  BottomLeftCorner  = 0x00002,
  BottomRightCorner = 0x00003
};
enum FillRule { OddEvenFill, WindingFill };

//------------------------------------------------------------------------------
// QString, for the particle fxs' port names (in std::string, UTF-8)

inline bool startsWith(const std::string &s, const std::string &prefix) {
  return s.compare(0, prefix.size(), prefix) == 0;
}
// QString::replace(before, "") of every occurrence
inline void removeAll(std::string &s, const std::string &before) {
  if (before.empty()) return;
  for (std::string::size_type i = s.find(before); i != std::string::npos;
       i = s.find(before, i))
    s.erase(i, before.size());
}
// QString::toInt() in base 10: spaces around, a sign, decimal digits and
// nothing else, within int; 0 otherwise
inline int toInt(const std::string &s) {
  auto space = [](char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\v' || c == '\f' ||
           c == '\r';
  };
  std::string::size_type b = 0, e = s.size();
  while (b < e && space(s[b])) ++b;
  while (e > b && space(s[e - 1])) --e;
  if (b == e) return 0;
  bool negative = false;
  if (s[b] == '+' || s[b] == '-') {
    negative = s[b] == '-';
    ++b;
  }
  if (b == e) return 0;
  long long value = 0;
  for (std::string::size_type i = b; i < e; ++i) {
    if (s[i] < '0' || s[i] > '9') return 0;
    value = value * 10 + (s[i] - '0');
    if (value > 2147483648LL) return 0;
  }
  if (negative) value = -value;
  if (value < -2147483648LL || value > 2147483647LL) return 0;
  return int(value);
}

//------------------------------------------------------------------------------
// QPoint

class Point {
  int xp = 0, yp = 0;

public:
  Point() = default;
  Point(int xpos, int ypos) : xp(xpos), yp(ypos) {}
  int x() const { return xp; }
  int y() const { return yp; }
  void setX(int x) { xp = x; }
  void setY(int y) { yp = y; }
  Point &operator+=(const Point &p) {
    xp += p.xp;
    yp += p.yp;
    return *this;
  }
  Point &operator-=(const Point &p) {
    xp -= p.xp;
    yp -= p.yp;
    return *this;
  }
  friend Point operator+(const Point &p1, const Point &p2) {
    return Point(p1.xp + p2.xp, p1.yp + p2.yp);
  }
  friend Point operator-(const Point &p1, const Point &p2) {
    return Point(p1.xp - p2.xp, p1.yp - p2.yp);
  }
  friend bool operator==(const Point &p1, const Point &p2) {
    return p1.xp == p2.xp && p1.yp == p2.yp;
  }
  friend bool operator!=(const Point &p1, const Point &p2) {
    return !(p1 == p2);
  }
};

//------------------------------------------------------------------------------
// QPointF

class PointF {
  double xp = 0, yp = 0;

public:
  PointF() = default;
  PointF(double xpos, double ypos) : xp(xpos), yp(ypos) {}
  PointF(const Point &p) : xp(p.x()), yp(p.y()) {}
  double x() const { return xp; }
  double y() const { return yp; }
  void setX(double x) { xp = x; }
  void setY(double y) { yp = y; }
  double &rx() { return xp; }
  double &ry() { return yp; }
  bool isNull() const { return qtlike::isNull(xp) && qtlike::isNull(yp); }
  PointF &operator+=(const PointF &p) {
    xp += p.xp;
    yp += p.yp;
    return *this;
  }
  PointF &operator-=(const PointF &p) {
    xp -= p.xp;
    yp -= p.yp;
    return *this;
  }
  PointF &operator*=(double c) {
    xp *= c;
    yp *= c;
    return *this;
  }
  PointF &operator/=(double divisor) {
    xp /= divisor;
    yp /= divisor;
    return *this;
  }
  friend PointF operator+(const PointF &p1, const PointF &p2) {
    return PointF(p1.xp + p2.xp, p1.yp + p2.yp);
  }
  friend PointF operator-(const PointF &p1, const PointF &p2) {
    return PointF(p1.xp - p2.xp, p1.yp - p2.yp);
  }
  friend PointF operator*(const PointF &p, double c) {
    return PointF(p.xp * c, p.yp * c);
  }
  friend PointF operator*(double c, const PointF &p) {
    return PointF(p.xp * c, p.yp * c);
  }
  friend PointF operator/(const PointF &p, double divisor) {
    return PointF(p.xp / divisor, p.yp / divisor);
  }
  friend PointF operator-(const PointF &p) { return PointF(-p.xp, -p.yp); }
  friend bool operator==(const PointF &p1, const PointF &p2) {
    return ((!p1.xp || !p2.xp) ? fuzzyIsNull(p1.xp - p2.xp)
                               : fuzzyCompare(p1.xp, p2.xp)) &&
           ((!p1.yp || !p2.yp) ? fuzzyIsNull(p1.yp - p2.yp)
                               : fuzzyCompare(p1.yp, p2.yp));
  }
  friend bool operator!=(const PointF &p1, const PointF &p2) {
    return !(p1 == p2);
  }
};

//------------------------------------------------------------------------------
// QSize, QRect (right and bottom are inside the rectangle; an empty one has
// a width of 0 or less)

class Size {
  int wd = -1, ht = -1;

public:
  Size() = default;
  Size(int w, int h) : wd(w), ht(h) {}
  int width() const { return wd; }
  int height() const { return ht; }
  void setWidth(int w) { wd = w; }
  void setHeight(int h) { ht = h; }
};

class Rect {
  int x1 = 0, y1 = 0, x2 = -1, y2 = -1;

public:
  Rect() = default;
  Rect(const Point &topLeft, const Point &bottomRight)
      : x1(topLeft.x())
      , y1(topLeft.y())
      , x2(bottomRight.x())
      , y2(bottomRight.y()) {}
  Rect(int left, int top, int width, int height)
      : x1(left), y1(top), x2(left + width - 1), y2(top + height - 1) {}
  int left() const { return x1; }
  int top() const { return y1; }
  int right() const { return x2; }
  int bottom() const { return y2; }
  int width() const { return x2 - x1 + 1; }
  int height() const { return y2 - y1 + 1; }
  bool isNull() const { return x2 == x1 - 1 && y2 == y1 - 1; }
  void setRect(int x, int y, int w, int h) {
    x1 = x;
    y1 = y;
    x2 = x + w - 1;
    y2 = y + h - 1;
  }
  // the text fx's box and picture (step 19f)
  Point center() const {
    return Point(int((static_cast<long long>(x1) + x2) / 2),
                 int((static_cast<long long>(y1) + y2) / 2));
  }
  void moveCenter(const Point& p) {
    int w = x2 - x1;
    int h = y2 - y1;
    x1    = p.x() - w / 2;
    y1    = p.y() - h / 2;
    x2    = x1 + w;
    y2    = y1 + h;
  }
  Rect adjusted(int xp1, int yp1, int xp2, int yp2) const {
    return Rect(Point(x1 + xp1, y1 + yp1), Point(x2 + xp2, y2 + yp2));
  }
  void setLeft(int pos) { x1 = pos; }
  void setRight(int pos) { x2 = pos; }
  void setTop(int pos) { y1 = pos; }
  void setBottom(int pos) { y2 = pos; }
};

//------------------------------------------------------------------------------
// QVector2D (float; length() and normalized() through double)

class Vector2D {
  float v[2] = {0.0f, 0.0f};

public:
  Vector2D() = default;
  Vector2D(float xpos, float ypos) : v{xpos, ypos} {}
  explicit Vector2D(const PointF &point)
      : v{float(point.x()), float(point.y())} {}
  explicit Vector2D(const Point &point)
      : v{float(point.x()), float(point.y())} {}
  float x() const { return v[0]; }
  float y() const { return v[1]; }
  void setX(float x) { v[0] = x; }
  void setY(float y) { v[1] = y; }
  float length() const {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]);
    return float(std::sqrt(len));
  }
  float lengthSquared() const { return v[0] * v[0] + v[1] * v[1]; }
  Vector2D normalized() const {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]);
    if (fuzzyIsNull(len - 1.0f)) return *this;
    if (!fuzzyIsNull(len)) {
      double sqrtLen = std::sqrt(len);
      return Vector2D(float(double(v[0]) / sqrtLen),
                      float(double(v[1]) / sqrtLen));
    }
    return Vector2D();
  }
  void normalize() {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]);
    if (fuzzyIsNull(len - 1.0f) || fuzzyIsNull(len)) return;
    len  = std::sqrt(len);
    v[0] = float(double(v[0]) / len);
    v[1] = float(double(v[1]) / len);
  }
  PointF toPointF() const { return PointF(double(v[0]), double(v[1])); }
  static float dotProduct(const Vector2D &v1, const Vector2D &v2) {
    return v1.v[0] * v2.v[0] + v1.v[1] * v2.v[1];
  }
  Vector2D &operator+=(const Vector2D &o) {
    v[0] += o.v[0];
    v[1] += o.v[1];
    return *this;
  }
  Vector2D &operator-=(const Vector2D &o) {
    v[0] -= o.v[0];
    v[1] -= o.v[1];
    return *this;
  }
  Vector2D &operator*=(float factor) {
    v[0] *= factor;
    v[1] *= factor;
    return *this;
  }
  Vector2D &operator/=(float divisor) {
    v[0] /= divisor;
    v[1] /= divisor;
    return *this;
  }
  friend Vector2D operator+(const Vector2D &v1, const Vector2D &v2) {
    return Vector2D(v1.v[0] + v2.v[0], v1.v[1] + v2.v[1]);
  }
  friend Vector2D operator-(const Vector2D &v1, const Vector2D &v2) {
    return Vector2D(v1.v[0] - v2.v[0], v1.v[1] - v2.v[1]);
  }
  friend Vector2D operator*(float factor, const Vector2D &vec) {
    return Vector2D(vec.v[0] * factor, vec.v[1] * factor);
  }
  friend Vector2D operator*(const Vector2D &vec, float factor) {
    return Vector2D(vec.v[0] * factor, vec.v[1] * factor);
  }
  friend Vector2D operator*(const Vector2D &v1, const Vector2D &v2) {
    return Vector2D(v1.v[0] * v2.v[0], v1.v[1] * v2.v[1]);
  }
  friend Vector2D operator/(const Vector2D &vec, float divisor) {
    return Vector2D(vec.v[0] / divisor, vec.v[1] / divisor);
  }
  friend Vector2D operator-(const Vector2D &vec) {
    return Vector2D(-vec.v[0], -vec.v[1]);
  }
};

//------------------------------------------------------------------------------
// QVector3D (float; length() and normalized() through double)

class Vector3D {
  float v[3] = {0.0f, 0.0f, 0.0f};

public:
  Vector3D() = default;
  Vector3D(float xpos, float ypos, float zpos) : v{xpos, ypos, zpos} {}
  float x() const { return v[0]; }
  float y() const { return v[1]; }
  float z() const { return v[2]; }
  void setX(float x) { v[0] = x; }
  void setY(float y) { v[1] = y; }
  void setZ(float z) { v[2] = z; }
  float length() const {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]) +
                 double(v[2]) * double(v[2]);
    return float(std::sqrt(len));
  }
  float lengthSquared() const {
    return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
  }
  Vector3D normalized() const {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]) +
                 double(v[2]) * double(v[2]);
    if (fuzzyIsNull(len - 1.0f)) return *this;
    if (!fuzzyIsNull(len)) {
      double sqrtLen = std::sqrt(len);
      return Vector3D(float(double(v[0]) / sqrtLen),
                      float(double(v[1]) / sqrtLen),
                      float(double(v[2]) / sqrtLen));
    }
    return Vector3D();
  }
  void normalize() {
    double len = double(v[0]) * double(v[0]) + double(v[1]) * double(v[1]) +
                 double(v[2]) * double(v[2]);
    if (fuzzyIsNull(len - 1.0f) || fuzzyIsNull(len)) return;
    len  = std::sqrt(len);
    v[0] = float(double(v[0]) / len);
    v[1] = float(double(v[1]) / len);
    v[2] = float(double(v[2]) / len);
  }
  static float dotProduct(const Vector3D &v1, const Vector3D &v2) {
    return v1.v[0] * v2.v[0] + v1.v[1] * v2.v[1] + v1.v[2] * v2.v[2];
  }
  static Vector3D crossProduct(const Vector3D &v1, const Vector3D &v2) {
    return Vector3D(v1.v[1] * v2.v[2] - v1.v[2] * v2.v[1],
                    v1.v[2] * v2.v[0] - v1.v[0] * v2.v[2],
                    v1.v[0] * v2.v[1] - v1.v[1] * v2.v[0]);
  }
  Vector3D &operator+=(const Vector3D &o) {
    v[0] += o.v[0];
    v[1] += o.v[1];
    v[2] += o.v[2];
    return *this;
  }
  Vector3D &operator-=(const Vector3D &o) {
    v[0] -= o.v[0];
    v[1] -= o.v[1];
    v[2] -= o.v[2];
    return *this;
  }
  Vector3D &operator*=(float factor) {
    v[0] *= factor;
    v[1] *= factor;
    v[2] *= factor;
    return *this;
  }
  Vector3D &operator/=(float divisor) {
    v[0] /= divisor;
    v[1] /= divisor;
    v[2] /= divisor;
    return *this;
  }
  friend Vector3D operator+(const Vector3D &v1, const Vector3D &v2) {
    return Vector3D(v1.v[0] + v2.v[0], v1.v[1] + v2.v[1], v1.v[2] + v2.v[2]);
  }
  friend Vector3D operator-(const Vector3D &v1, const Vector3D &v2) {
    return Vector3D(v1.v[0] - v2.v[0], v1.v[1] - v2.v[1], v1.v[2] - v2.v[2]);
  }
  friend Vector3D operator*(float factor, const Vector3D &vec) {
    return Vector3D(vec.v[0] * factor, vec.v[1] * factor, vec.v[2] * factor);
  }
  friend Vector3D operator*(const Vector3D &vec, float factor) {
    return Vector3D(vec.v[0] * factor, vec.v[1] * factor, vec.v[2] * factor);
  }
  friend Vector3D operator*(const Vector3D &v1, const Vector3D &v2) {
    return Vector3D(v1.v[0] * v2.v[0], v1.v[1] * v2.v[1], v1.v[2] * v2.v[2]);
  }
  friend Vector3D operator/(const Vector3D &vec, float divisor) {
    return Vector3D(vec.v[0] / divisor, vec.v[1] / divisor,
                    vec.v[2] / divisor);
  }
  friend Vector3D operator-(const Vector3D &vec) {
    return Vector3D(-vec.v[0], -vec.v[1], -vec.v[2]);
  }
};

//------------------------------------------------------------------------------
// QMatrix (the 2D affine matrix of Qt 5; rotate() takes degrees)

class Matrix {
  double m11 = 1, m12 = 0, m21 = 0, m22 = 1, dx = 0, dy = 0;

public:
  Matrix() = default;
  Matrix &rotate(double a) {
    double sina = 0;
    double cosa = 0;
    if (a == 90. || a == -270.)
      sina = 1;
    else if (a == 270. || a == -90.)
      sina = -1;
    else if (a == 180.)
      cosa = -1;
    else {
      double b = 0.017453292519943295769 * a;
      sinCos(b, sina, cosa);
    }
    double tmp11 = cosa * m11 + sina * m21;
    double tmp12 = cosa * m12 + sina * m22;
    double tmp21 = -sina * m11 + cosa * m21;
    double tmp22 = -sina * m12 + cosa * m22;
    m11          = tmp11;
    m12          = tmp12;
    m21          = tmp21;
    m22          = tmp22;
    return *this;
  }
  PointF map(const PointF &point) const {
    double fx = point.x();
    double fy = point.y();
    return PointF(m11 * fx + m21 * fy + dx, m12 * fx + m22 * fy + dy);
  }
  double m_11() const { return m11; }
  double m_12() const { return m12; }
  double m_21() const { return m21; }
  double m_22() const { return m22; }
};

//------------------------------------------------------------------------------
// QTransform, affine only. It remembers what kind of transformation it is
// (none, translation, scaling, rotation, shear); that decides the formulas
// of the product, the mapping and the inverse, as in Qt.

class Transform {
public:
  enum TransformationType {
    TxNone      = 0x00,
    TxTranslate = 0x01,
    TxScale     = 0x02,
    TxRotate    = 0x04,
    TxShear     = 0x08,
    TxProject   = 0x10
  };

private:
  double m11 = 1, m12 = 0, m21 = 0, m22 = 1, mdx = 0, mdy = 0;
  mutable int m_type  = TxNone;
  mutable int m_dirty = TxNone;

  TransformationType inline_type() const {
    if (m_dirty == TxNone) return static_cast<TransformationType>(m_type);
    return type();
  }

public:
  Transform() = default;

  double m_11() const { return m11; }
  double m_12() const { return m12; }
  double m_21() const { return m21; }
  double m_22() const { return m22; }
  double dx() const { return mdx; }
  double dy() const { return mdy; }

  TransformationType type() const {
    if (m_dirty == TxNone || m_dirty < m_type)
      return static_cast<TransformationType>(m_type);
    switch (static_cast<TransformationType>(m_dirty)) {
    case TxProject:
    case TxShear:
    case TxRotate:
      if (!fuzzyIsNull(m12) || !fuzzyIsNull(m21)) {
        const double dot = m11 * m21 + m12 * m22;
        if (fuzzyIsNull(dot))
          m_type = TxRotate;
        else
          m_type = TxShear;
        break;
      }
      // fall through
    case TxScale:
      if (!fuzzyIsNull(m11 - 1) || !fuzzyIsNull(m22 - 1)) {
        m_type = TxScale;
        break;
      }
      // fall through
    case TxTranslate:
      if (!fuzzyIsNull(mdx) || !fuzzyIsNull(mdy)) {
        m_type = TxTranslate;
        break;
      }
      // fall through
    case TxNone:
      m_type = TxNone;
      break;
    }
    m_dirty = TxNone;
    return static_cast<TransformationType>(m_type);
  }

  Transform &scale(double sx, double sy) {
    if (sx == 1 && sy == 1) return *this;
    switch (inline_type()) {
    case TxNone:
    case TxTranslate:
      m11 = sx;
      m22 = sy;
      break;
    case TxProject:
    case TxRotate:
    case TxShear:
      m12 *= sx;
      m21 *= sy;
      // fall through
    case TxScale:
      m11 *= sx;
      m22 *= sy;
      break;
    }
    if (m_dirty < TxScale) m_dirty = TxScale;
    return *this;
  }

  // about the Z axis
  Transform &rotateRadians(double a) {
    double sina, cosa;
    sinCos(a, sina, cosa);
    switch (inline_type()) {
    case TxNone:
    case TxTranslate:
      m11 = cosa;
      m12 = sina;
      m21 = -sina;
      m22 = cosa;
      break;
    case TxScale: {
      double tm11 = cosa * m11;
      double tm12 = sina * m22;
      double tm21 = -sina * m11;
      double tm22 = cosa * m22;
      m11         = tm11;
      m12         = tm12;
      m21         = tm21;
      m22         = tm22;
      break;
    }
    case TxProject:
    case TxRotate:
    case TxShear: {
      double tm11 = cosa * m11 + sina * m21;
      double tm12 = cosa * m12 + sina * m22;
      double tm21 = -sina * m11 + cosa * m21;
      double tm22 = -sina * m12 + cosa * m22;
      m11         = tm11;
      m12         = tm12;
      m21         = tm21;
      m22         = tm22;
      break;
    }
    }
    if (m_dirty < TxRotate) m_dirty = TxRotate;
    return *this;
  }

  Transform inverted(bool *invertible = nullptr) const {
    Transform invert;
    bool inv = true;
    switch (inline_type()) {
    case TxNone:
      break;
    case TxTranslate:
      invert.mdx = -mdx;
      invert.mdy = -mdy;
      break;
    case TxScale:
      inv = !fuzzyIsNull(m11);
      inv &= !fuzzyIsNull(m22);
      if (inv) {
        invert.m11 = 1. / m11;
        invert.m22 = 1. / m22;
        invert.mdx = -mdx * invert.m11;
        invert.mdy = -mdy * invert.m22;
      }
      break;
    default: {
      // QMatrix::inverted()
      double dtr = m11 * m22 - m12 * m21;
      if (dtr == 0.0)
        inv = false;
      else {
        double dinv = 1.0 / dtr;
        invert.m11  = m22 * dinv;
        invert.m12  = -m12 * dinv;
        invert.m21  = -m21 * dinv;
        invert.m22  = m11 * dinv;
        invert.mdx  = (m21 * mdy - m22 * mdx) * dinv;
        invert.mdy  = (m12 * mdx - m11 * mdy) * dinv;
      }
      break;
    }
    }
    if (invertible) *invertible = inv;
    if (inv) {
      // inverting doesn't change the type
      invert.m_type  = m_type;
      invert.m_dirty = m_dirty;
    }
    return invert;
  }

  Transform operator*(const Transform &m) const {
    const TransformationType otherType = m.inline_type();
    if (otherType == TxNone) return *this;
    const TransformationType thisType = inline_type();
    if (thisType == TxNone) return m;

    Transform t;
    TransformationType type = std::max(thisType, otherType);
    switch (type) {
    case TxNone:
      break;
    case TxTranslate:
      t.mdx = mdx + m.mdx;
      t.mdy = mdy + m.mdy;
      break;
    case TxScale: {
      double tm11 = m11 * m.m11;
      double tm22 = m22 * m.m22;
      double tm31 = mdx * m.m11 + m.mdx;
      double tm32 = mdy * m.m22 + m.mdy;
      t.m11       = tm11;
      t.m22       = tm22;
      t.mdx       = tm31;
      t.mdy       = tm32;
      break;
    }
    case TxRotate:
    case TxShear:
    case TxProject: {
      double tm11 = m11 * m.m11 + m12 * m.m21;
      double tm12 = m11 * m.m12 + m12 * m.m22;
      double tm21 = m21 * m.m11 + m22 * m.m21;
      double tm22 = m21 * m.m12 + m22 * m.m22;
      double tm31 = mdx * m.m11 + mdy * m.m21 + m.mdx;
      double tm32 = mdx * m.m12 + mdy * m.m22 + m.mdy;
      t.m11       = tm11;
      t.m12       = tm12;
      t.m21       = tm21;
      t.m22       = tm22;
      t.mdx       = tm31;
      t.mdy       = tm32;
      break;
    }
    }
    t.m_dirty = type;
    t.m_type  = type;
    return t;
  }

  PointF map(const PointF &p) const {
    double fx = p.x();
    double fy = p.y();
    double x = 0, y = 0;
    switch (inline_type()) {
    case TxNone:
      x = fx;
      y = fy;
      break;
    case TxTranslate:
      x = fx + mdx;
      y = fy + mdy;
      break;
    case TxScale:
      x = m11 * fx + mdx;
      y = m22 * fy + mdy;
      break;
    case TxRotate:
    case TxShear:
    case TxProject:
      x = m11 * fx + m21 * fy + mdx;
      y = m12 * fx + m22 * fy + mdy;
      break;
    }
    return PointF(x, y);
  }
};

//------------------------------------------------------------------------------
// QMatrix4x4: float elements; the inverse through double

class Matrix4x4 {
  float m[4][4];  // [column][row]

  static double det2(const double mm[4][4], int col0, int col1, int row0,
                     int row1) {
    return mm[col0][row0] * mm[col1][row1] - mm[col0][row1] * mm[col1][row0];
  }
  static double det3(const double mm[4][4], int col0, int col1, int col2,
                     int row0, int row1, int row2) {
    return mm[col0][row0] * det2(mm, col1, col2, row1, row2) -
           mm[col1][row0] * det2(mm, col0, col2, row1, row2) +
           mm[col2][row0] * det2(mm, col0, col1, row1, row2);
  }
  static double det4(const double mm[4][4]) {
    double det;
    det = mm[0][0] * det3(mm, 1, 2, 3, 1, 2, 3);
    det -= mm[1][0] * det3(mm, 0, 2, 3, 1, 2, 3);
    det += mm[2][0] * det3(mm, 0, 1, 3, 1, 2, 3);
    det -= mm[3][0] * det3(mm, 0, 1, 2, 1, 2, 3);
    return det;
  }

public:
  // the identity
  Matrix4x4() {
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r) m[c][r] = (c == r) ? 1.0f : 0.0f;
  }
  // row by row, as Qt's (the elements are floats)
  Matrix4x4(float m11, float m12, float m13, float m14, float m21, float m22,
            float m23, float m24, float m31, float m32, float m33, float m34,
            float m41, float m42, float m43, float m44) {
    m[0][0] = m11;
    m[0][1] = m21;
    m[0][2] = m31;
    m[0][3] = m41;
    m[1][0] = m12;
    m[1][1] = m22;
    m[1][2] = m32;
    m[1][3] = m42;
    m[2][0] = m13;
    m[2][1] = m23;
    m[2][2] = m33;
    m[2][3] = m43;
    m[3][0] = m14;
    m[3][1] = m24;
    m[3][2] = m34;
    m[3][3] = m44;
  }
  float operator()(int row, int column) const { return m[column][row]; }

  // as Qt's for a general matrix (one made from sixteen values)
  Matrix4x4 inverted(bool *invertible = nullptr) const {
    double mm[4][4];
    for (int i = 0; i < 4; ++i)
      for (int j = 0; j < 4; ++j) mm[i][j] = double(m[i][j]);
    double det = det4(mm);
    if (det == 0.0f) {
      if (invertible) *invertible = false;
      return Matrix4x4();
    }
    det = 1.0f / det;
    Matrix4x4 inv;
    inv.m[0][0] = det3(mm, 1, 2, 3, 1, 2, 3) * det;
    inv.m[0][1] = -det3(mm, 0, 2, 3, 1, 2, 3) * det;
    inv.m[0][2] = det3(mm, 0, 1, 3, 1, 2, 3) * det;
    inv.m[0][3] = -det3(mm, 0, 1, 2, 1, 2, 3) * det;
    inv.m[1][0] = -det3(mm, 1, 2, 3, 0, 2, 3) * det;
    inv.m[1][1] = det3(mm, 0, 2, 3, 0, 2, 3) * det;
    inv.m[1][2] = -det3(mm, 0, 1, 3, 0, 2, 3) * det;
    inv.m[1][3] = det3(mm, 0, 1, 2, 0, 2, 3) * det;
    inv.m[2][0] = det3(mm, 1, 2, 3, 0, 1, 3) * det;
    inv.m[2][1] = -det3(mm, 0, 2, 3, 0, 1, 3) * det;
    inv.m[2][2] = det3(mm, 0, 1, 3, 0, 1, 3) * det;
    inv.m[2][3] = -det3(mm, 0, 1, 2, 0, 1, 3) * det;
    inv.m[3][0] = -det3(mm, 1, 2, 3, 0, 1, 2) * det;
    inv.m[3][1] = det3(mm, 0, 2, 3, 0, 1, 2) * det;
    inv.m[3][2] = -det3(mm, 0, 1, 3, 0, 1, 2) * det;
    inv.m[3][3] = det3(mm, 0, 1, 2, 0, 1, 2) * det;
    if (invertible) *invertible = true;
    return inv;
  }
};

//------------------------------------------------------------------------------
// QPolygonF, for the point-in-polygon test

class PolygonF {
  std::vector<PointF> pts;

  static void isectLine(const PointF &p1, const PointF &p2, const PointF &pos,
                        int *winding) {
    double x1 = p1.x();
    double y1 = p1.y();
    double x2 = p2.x();
    double y2 = p2.y();
    double y  = pos.y();
    int dir   = 1;
    if (fuzzyCompare(y1, y2)) {
      // ignore horizontal lines according to scan conversion rule
      return;
    } else if (y2 < y1) {
      double x_tmp = x2;
      x2           = x1;
      x1           = x_tmp;
      double y_tmp = y2;
      y2           = y1;
      y1           = y_tmp;
      dir          = -1;
    }
    if (y >= y1 && y < y2) {
      double x = x1 + ((x2 - x1) / (y2 - y1)) * (y - y1);
      // count up the winding number if we're
      if (x <= pos.x()) (*winding) += dir;
    }
  }

public:
  PolygonF &operator<<(const PointF &p) {
    pts.push_back(p);
    return *this;
  }
  int size() const { return int(pts.size()); }
  bool isEmpty() const { return pts.empty(); }
  const PointF &at(int i) const { return pts[i]; }

  bool containsPoint(const PointF &pt, FillRule fillRule) const {
    if (isEmpty()) return false;
    int winding_number = 0;
    PointF last_pt     = at(0);
    PointF last_start  = at(0);
    for (int i = 1; i < size(); ++i) {
      const PointF &e = at(i);
      isectLine(last_pt, e, pt, &winding_number);
      last_pt = e;
    }
    // implicitly close last subpath
    if (last_pt != last_start)
      isectLine(last_pt, last_start, pt, &winding_number);
    return (fillRule == WindingFill ? (winding_number != 0)
                                    : ((winding_number % 2) != 0));
  }
};

}  // namespace qtlike

#endif
