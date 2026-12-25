// stdfx/qtlike.h against Qt (step 19d of doc/nexttoonz_core_noqt.md): every
// operation of the copied value types gives the same bits as the Qt class
// it copies, on random and on special inputs. The effects that used Qt's
// classes compute with these copies since step 19d; a difference here would
// change their pixels. Runs in the build that has Qt (the copies are what
// the build without Qt compiles).

#include <gtest/gtest.h>

#include "../../../toonz/sources/stdfx/qtlike.h"

#include <QMatrix>
#include <QMatrix4x4>
#include <QPoint>
#include <QPointF>
#include <QPolygonF>
#include <QRect>
#include <QSize>
#include <QString>
#include <QTransform>
#include <QVector2D>
#include <QVector3D>

#include <cmath>
#include <cstdint>
#include <cstring>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr int kRounds = 20000;

template <typename T>
bool sameBits(T a, T b) {
  return std::memcmp(&a, &b, sizeof(T)) == 0;
}

std::string bits(double d) {
  std::ostringstream os;
  os.precision(17);
  os << d;
  return os.str();
}

#define EXPECT_SAME(a, b)                                            \
  EXPECT_TRUE(sameBits(a, b)) << #a << " = " << bits(a) << ", " << #b \
                              << " = " << bits(b)

// Inputs with the values the operations treat specially mixed in: zeros of
// both signs, one, exact right angles, the tiny and the near-equal.
class Inputs {
  std::mt19937_64 m_rng;

public:
  explicit Inputs(uint64_t seed) : m_rng(seed) {}

  double any(double range = 1000.0) {
    std::uniform_int_distribution<int> pick(0, 19);
    std::uniform_real_distribution<double> u(-range, range);
    switch (pick(m_rng)) {
    case 0:
      return 0.0;
    case 1:
      return -0.0;
    case 2:
      return 1.0;
    case 3:
      return -1.0;
    case 4:
      return u(m_rng) * 1e-7;
    case 5:
      return std::ldexp(u(m_rng), -40);
    case 6:
      return std::round(u(m_rng));
    default:
      return u(m_rng);
    }
  }
  double positive(double lo, double hi) {
    std::uniform_real_distribution<double> u(lo, hi);
    return u(m_rng);
  }
  int integer(int lo, int hi) {
    std::uniform_int_distribution<int> u(lo, hi);
    return u(m_rng);
  }
  double angleDegrees() {
    static const double special[] = {0.,   90.,  -90., 180., -180.,
                                     270., -270., 360., 45.,  -45.};
    if (integer(0, 3) == 0) return special[integer(0, 9)];
    return any(400.0);
  }
  double angleRadians() {
    static const double special[] = {0.0, -0.0, M_PI, -M_PI, M_PI / 2,
                                     -M_PI / 2};
    if (integer(0, 4) == 0) return special[integer(0, 5)];
    return any(7.0);
  }
};

//------------------------------------------------------------------------------

void expectSame(const qtlike::Vector2D &a, const QVector2D &q) {
  EXPECT_SAME(a.x(), q.x());
  EXPECT_SAME(a.y(), q.y());
}
void expectSame(const qtlike::Vector3D &a, const QVector3D &q) {
  EXPECT_SAME(a.x(), q.x());
  EXPECT_SAME(a.y(), q.y());
  EXPECT_SAME(a.z(), q.z());
}
void expectSame(const qtlike::PointF &a, const QPointF &q) {
  EXPECT_SAME(a.x(), q.x());
  EXPECT_SAME(a.y(), q.y());
}
void expectSame(const qtlike::Transform &a, const QTransform &q) {
  EXPECT_EQ(int(a.type()), int(q.type()));
  EXPECT_SAME(a.m_11(), q.m11());
  EXPECT_SAME(a.m_12(), q.m12());
  EXPECT_SAME(a.m_21(), q.m21());
  EXPECT_SAME(a.m_22(), q.m22());
  EXPECT_SAME(a.dx(), q.dx());
  EXPECT_SAME(a.dy(), q.dy());
}

}  // namespace

//------------------------------------------------------------------------------

TEST(QtLike, PointAndPointF) {
  Inputs in(1);
  for (int i = 0; i < kRounds; ++i) {
    const double x1 = in.any(), y1 = in.any(), x2 = in.any(), y2 = in.any();
    const double c = in.any(10.0);
    const qtlike::PointF a(x1, y1), b(x2, y2);
    const QPointF qa(x1, y1), qb(x2, y2);
    expectSame(a + b, qa + qb);
    expectSame(a - b, qa - qb);
    expectSame(a * c, qa * c);
    expectSame(c * a, c * qa);
    if (c != 0) expectSame(a / c, qa / c);
    expectSame(-a, -qa);
    EXPECT_EQ(a == b, qa == qb);
    EXPECT_EQ(a.isNull(), qa.isNull());
    // nearly equal points
    const qtlike::PointF n(x1 * (1 + 1e-13), y1);
    const QPointF qn(x1 * (1 + 1e-13), y1);
    EXPECT_EQ(a == n, qa == qn);
    EXPECT_EQ(a != n, qa != qn);

    const int ix = in.integer(-5000, 5000), iy = in.integer(-5000, 5000);
    const qtlike::Point p(ix, iy), d(in.integer(-9, 9), in.integer(-9, 9));
    const QPoint qp(ix, iy), qd(d.x(), d.y());
    EXPECT_EQ((p + d).x(), (qp + qd).x());
    EXPECT_EQ((p + d).y(), (qp + qd).y());
    EXPECT_EQ((p - d).x(), (qp - qd).x());
    EXPECT_EQ((p - d).y(), (qp - qd).y());
    // from doubles, as the effects make them (truncation)
    const qtlike::Point f(std::floor(x1), std::floor(y1));
    const QPoint qf(std::floor(x1), std::floor(y1));
    EXPECT_EQ(f.x(), qf.x());
    EXPECT_EQ(f.y(), qf.y());
  }
}

TEST(QtLike, RectAndSize) {
  Inputs in(2);
  const qtlike::Rect e;
  const QRect qe;
  EXPECT_EQ(e.width(), qe.width());
  EXPECT_EQ(e.height(), qe.height());
  EXPECT_EQ(e.left(), qe.left());
  EXPECT_EQ(e.top(), qe.top());
  const qtlike::Size s;
  const QSize qs;
  EXPECT_EQ(s.width(), qs.width());
  EXPECT_EQ(s.height(), qs.height());
  for (int i = 0; i < kRounds; ++i) {
    const int x1 = in.integer(-100, 100), y1 = in.integer(-100, 100);
    const int x2 = in.integer(-100, 100), y2 = in.integer(-100, 100);
    // corners in any order: the effects make inverted ones too
    const qtlike::Rect r(qtlike::Point(x1, y1), qtlike::Point(x2, y2));
    const QRect qr(QPoint(x1, y1), QPoint(x2, y2));
    EXPECT_EQ(r.left(), qr.left());
    EXPECT_EQ(r.top(), qr.top());
    EXPECT_EQ(r.right(), qr.right());
    EXPECT_EQ(r.bottom(), qr.bottom());
    EXPECT_EQ(r.width(), qr.width());
    EXPECT_EQ(r.height(), qr.height());
    const qtlike::Rect w(x1, y1, x2, y2);
    const QRect qw(x1, y1, x2, y2);
    EXPECT_EQ(w.right(), qw.right());
    EXPECT_EQ(w.bottom(), qw.bottom());
    EXPECT_EQ(w.width(), qw.width());
    EXPECT_EQ(w.height(), qw.height());

    EXPECT_EQ(r.isNull(), qr.isNull());
    EXPECT_EQ(w.isNull(), qw.isNull());
    // grown pixel by pixel, as the soap bubble's region boxes
    qtlike::Rect g;
    QRect qg;
    EXPECT_EQ(g.isNull(), qg.isNull());
    g.setRect(x1, y1, 1, 1);
    qg.setRect(x1, y1, 1, 1);
    EXPECT_EQ(g.isNull(), qg.isNull());
    g.setLeft(x2);
    qg.setLeft(x2);
    g.setRight(y2);
    qg.setRight(y2);
    g.setTop(y1 - 3);
    qg.setTop(y1 - 3);
    g.setBottom(x1 + 2);
    qg.setBottom(x1 + 2);
    EXPECT_EQ(g.left(), qg.left());
    EXPECT_EQ(g.right(), qg.right());
    EXPECT_EQ(g.top(), qg.top());
    EXPECT_EQ(g.bottom(), qg.bottom());
    EXPECT_EQ(g.width(), qg.width());
    EXPECT_EQ(g.height(), qg.height());
    EXPECT_EQ(g.isNull(), qg.isNull());

    // centred and shrunk, as the text fx's box and picture
    const int cx = in.integer(-300, 300), cy = in.integer(-300, 300);
    const double fw = in.positive(0, 400), fh = in.positive(0, 400);
    qtlike::Rect box(0, 0, fw, fh);
    QRect qbox(0, 0, fw, fh);
    box.moveCenter(qtlike::Point(cx, cy));
    qbox.moveCenter(QPoint(cx, cy));
    EXPECT_EQ(box.left(), qbox.left());
    EXPECT_EQ(box.top(), qbox.top());
    EXPECT_EQ(box.width(), qbox.width());
    EXPECT_EQ(box.height(), qbox.height());
    EXPECT_EQ(box.center().x(), qbox.center().x());
    EXPECT_EQ(box.center().y(), qbox.center().y());
    EXPECT_EQ(r.center().x(), qr.center().x());
    EXPECT_EQ(r.center().y(), qr.center().y());
    const double lw        = in.positive(0, 20);
    const qtlike::Rect in2 = box.adjusted(lw / 2, lw / 2, -lw / 2, -lw / 2);
    const QRect qin2       = qbox.adjusted(lw / 2, lw / 2, -lw / 2, -lw / 2);
    EXPECT_EQ(in2.left(), qin2.left());
    EXPECT_EQ(in2.top(), qin2.top());
    EXPECT_EQ(in2.width(), qin2.width());
    EXPECT_EQ(in2.height(), qin2.height());

    // sizes set from doubles (truncation), as the soap bubble's
    const double dw = std::pow(2, in.integer(0, 6)) * in.positive(0, 40);
    qtlike::Size z;
    QSize qz;
    z.setWidth(dw);
    qz.setWidth(dw);
    z.setHeight(dw + 1);
    qz.setHeight(dw + 1);
    EXPECT_EQ(z.width(), qz.width());
    EXPECT_EQ(z.height(), qz.height());
  }
}

TEST(QtLike, Vector2D) {
  Inputs in(3);
  for (int i = 0; i < kRounds; ++i) {
    const double x = in.any(), y = in.any(), c = in.any(10.0);
    const qtlike::Vector2D a(x, y), b(in.any(), in.any());
    const QVector2D qa(x, y), qb(b.x(), b.y());
    expectSame(a, qa);
    expectSame(qtlike::Vector2D(qtlike::PointF(x, y)),
               QVector2D(QPointF(x, y)));
    expectSame(qtlike::Vector2D(qtlike::Point(int(x), int(y))),
               QVector2D(QPoint(int(x), int(y))));
    expectSame(a + b, qa + qb);
    expectSame(a - b, qa - qb);
    expectSame(a * b, qa * qb);
    expectSame(float(c) * a, float(c) * qa);
    expectSame(a * c, qa * c);
    if (float(c) != 0) expectSame(a / c, qa / c);
    expectSame(-a, -qa);
    EXPECT_SAME(a.length(), qa.length());
    EXPECT_SAME(a.lengthSquared(), qa.lengthSquared());
    expectSame(a.normalized(), qa.normalized());
    EXPECT_SAME(qtlike::Vector2D::dotProduct(a, b),
                QVector2D::dotProduct(qa, qb));
    expectSame(a.toPointF(), qa.toPointF());
    qtlike::Vector2D n = a;
    QVector2D qn       = qa;
    n.normalize();
    qn.normalize();
    expectSame(n, qn);
    if (float(c) != 0) {
      n /= c;
      qn /= c;
      expectSame(n, qn);
    }
    // vectors of length one within Qt's tolerance are left as they are
    const double t = in.angleRadians();
    const qtlike::Vector2D u(std::cos(t), std::sin(t));
    const QVector2D qu(std::cos(t), std::sin(t));
    expectSame(u.normalized(), qu.normalized());
    EXPECT_SAME(u.length(), qu.length());
  }
}

TEST(QtLike, Vector3D) {
  Inputs in(4);
  for (int i = 0; i < kRounds; ++i) {
    const double x = in.any(), y = in.any(), z = in.any(), c = in.any(10.0);
    // double arguments, converted to float as Qt's constructor does
    const qtlike::Vector3D a(x, y, z), b(in.any(), in.any(), in.any());
    const QVector3D qa(x, y, z), qb(b.x(), b.y(), b.z());
    expectSame(a, qa);
    expectSame(a + b, qa + qb);
    expectSame(a - b, qa - qb);
    expectSame(a * b, qa * qb);
    expectSame(float(c) * a, float(c) * qa);
    expectSame(a * c, qa * c);
    expectSame(a * (1.0 - c), qa * (1.0 - c));
    if (float(c) != 0) expectSame(a / c, qa / c);
    expectSame(-a, -qa);
    EXPECT_SAME(a.length(), qa.length());
    EXPECT_SAME(a.lengthSquared(), qa.lengthSquared());
    expectSame(a.normalized(), qa.normalized());
    EXPECT_SAME(qtlike::Vector3D::dotProduct(a, b),
                QVector3D::dotProduct(qa, qb));
    expectSame(qtlike::Vector3D::crossProduct(a, b),
               QVector3D::crossProduct(qa, qb));
    qtlike::Vector3D s = a;
    QVector3D qs       = qa;
    s += b;
    qs += qb;
    s -= a * c;
    qs -= qa * c;
    s.setY(y * 2.0);
    qs.setY(y * 2.0);
    s.setZ(-z);
    qs.setZ(-z);
    expectSame(s, qs);
    s.normalize();
    qs.normalize();
    expectSame(s, qs);
    // unit vectors, as the floor bump's sun and normals
    const double az = in.angleRadians(), el = in.angleRadians();
    const qtlike::Vector3D u(std::sin(az) * std::cos(el), std::sin(el),
                             std::cos(az) * std::cos(el));
    const QVector3D qu(std::sin(az) * std::cos(el), std::sin(el),
                       std::cos(az) * std::cos(el));
    expectSame(u.normalized(), qu.normalized());
    qtlike::Vector3D w = u;
    QVector3D qw       = qu;
    w.normalize();
    qw.normalize();
    expectSame(w, qw);
    qtlike::Vector3D zero;
    QVector3D qzero;
    zero.normalize();
    qzero.normalize();
    expectSame(zero, qzero);
  }
}

TEST(QtLike, Matrix) {
  Inputs in(5);
  for (int i = 0; i < kRounds; ++i) {
    const double a = in.angleDegrees();
    qtlike::Matrix m;
    QMatrix qm;
    m.rotate(a);
    qm.rotate(a);
    EXPECT_SAME(m.m_11(), qm.m11());
    EXPECT_SAME(m.m_12(), qm.m12());
    EXPECT_SAME(m.m_21(), qm.m21());
    EXPECT_SAME(m.m_22(), qm.m22());
    // twice: the second rotation goes through the full product
    const double b = in.angleDegrees();
    m.rotate(b);
    qm.rotate(b);
    const double x = in.any(), y = in.any();
    expectSame(m.map(qtlike::PointF(x, y)), qm.map(QPointF(x, y)));
    // the floor bump's camera tilt: an angle in radians made degrees
    const double el = in.angleRadians();
    qtlike::Matrix tilt;
    QMatrix qtilt;
    tilt.rotate(-el / (M_PI / 180.0));
    qtilt.rotate(-el / (M_PI / 180.0));
    expectSame(tilt.map(qtlike::PointF(x, y)), qtilt.map(QPointF(x, y)));
  }
}

TEST(QtLike, TransformAsTheBlursUseIt) {
  Inputs in(6);
  for (int i = 0; i < kRounds; ++i) {
    // the ellipse of the radial and rotate blurs
    const double ratio  = in.integer(0, 5) == 0 ? 1.0 : in.positive(0.1, 10);
    const double angle  = in.angleRadians();
    const double axis_x = 2.0 * ratio / (ratio + 1.0);
    const double axis_y = axis_x / ratio;
    const qtlike::Transform tr =
        qtlike::Transform().rotateRadians(angle).scale(axis_x, axis_y);
    const QTransform qtr = QTransform().rotateRadians(angle).scale(axis_x, axis_y);
    expectSame(tr, qtr);
    const qtlike::Transform inv = qtlike::Transform(tr).inverted();
    const QTransform qinv       = QTransform(qtr).inverted();
    expectSame(inv, qinv);
    const qtlike::Transform inv2 = qtlike::Transform()
                                       .rotateRadians(angle)
                                       .scale(axis_x, axis_y)
                                       .inverted();
    const QTransform qinv2 =
        QTransform().rotateRadians(angle).scale(axis_x, axis_y).inverted();
    expectSame(inv2, qinv2);

    const float vx = in.any(500.0), vy = in.any(500.0);
    const qtlike::Vector2D v(vx, vy);
    const QVector2D qv(vx, vy);
    const float s       = float(in.positive(0, 2));
    const double sample = in.angleRadians();
    // the three products the blurs map their samples with
    expectSame((inv * qtlike::Transform(tr).rotateRadians(sample))
                   .map(v.toPointF()),
               (qinv * QTransform(qtr).rotateRadians(sample))
                   .map(qv.toPointF()));
    expectSame((inv * qtlike::Transform(tr).scale(s, s)).map(v.toPointF()),
               (qinv * QTransform(qtr).scale(s, s)).map(qv.toPointF()));
    expectSame((inv * qtlike::Transform(tr).rotateRadians(sample).scale(s, s))
                   .map(v.toPointF()),
               (qinv * QTransform(qtr).rotateRadians(sample).scale(s, s))
                   .map(qv.toPointF()));
    EXPECT_SAME(qtlike::Vector2D(inv.map(v.toPointF())).length(),
                QVector2D(qinv.map(qv.toPointF())).length());
    EXPECT_SAME(qtlike::Vector2D(inv.map(v.toPointF())).lengthSquared(),
                QVector2D(qinv.map(qv.toPointF())).lengthSquared());
  }
}

TEST(QtLike, TransformInAnyOrder) {
  // random chains of the operations the copy has, checked after each step
  Inputs in(7);
  for (int i = 0; i < kRounds / 4; ++i) {
    qtlike::Transform t, u;
    QTransform qt, qu;
    for (int step = 0; step < 8; ++step) {
      switch (in.integer(0, 5)) {
      case 0: {
        const double a = in.angleRadians();
        t.rotateRadians(a);
        qt.rotateRadians(a);
        break;
      }
      case 1: {
        const double sx = in.integer(0, 3) == 0 ? 1.0 : in.any(4.0);
        const double sy = in.integer(0, 3) == 0 ? sx : in.any(4.0);
        t.scale(sx, sy);
        qt.scale(sx, sy);
        break;
      }
      case 2: {
        bool ok = false, qok = false;
        const qtlike::Transform r = t.inverted(&ok);
        const QTransform qr       = qt.inverted(&qok);
        EXPECT_EQ(ok, qok);
        expectSame(r, qr);
        t  = r;
        qt = qr;
        break;
      }
      case 3:
        t  = t * u;
        qt = qt * qu;
        break;
      case 4:
        t  = u * t;
        qt = qu * qt;
        break;
      case 5: {
        const double a = in.angleRadians();
        u.rotateRadians(a);
        qu.rotateRadians(a);
        break;
      }
      }
      const double x = in.any(), y = in.any();
      expectSame(t.map(qtlike::PointF(x, y)), qt.map(QPointF(x, y)));
      expectSame(t, qt);
    }
  }
}

TEST(QtLike, Matrix4x4Inverse) {
  // the classic particles' cubic through four points
  Inputs in(8);
  for (int i = 0; i < kRounds; ++i) {
    double u[4];
    u[0] = 0.;
    for (int k = 1; k < 4; ++k)
      u[k] = u[k - 1] + (in.integer(0, 9) == 0 ? 0.0 : in.positive(0, 300));
    const qtlike::Matrix4x4 m(
        u[0] * u[0] * u[0], u[0] * u[0], u[0], 1., u[1] * u[1] * u[1],
        u[1] * u[1], u[1], 1., u[2] * u[2] * u[2], u[2] * u[2], u[2], 1.,
        u[3] * u[3] * u[3], u[3] * u[3], u[3], 1.);
    const QMatrix4x4 qm(
        u[0] * u[0] * u[0], u[0] * u[0], u[0], 1., u[1] * u[1] * u[1],
        u[1] * u[1], u[1], 1., u[2] * u[2] * u[2], u[2] * u[2], u[2], 1.,
        u[3] * u[3] * u[3], u[3] * u[3], u[3], 1.);
    bool ok = false, qok = false;
    const qtlike::Matrix4x4 r = m.inverted(&ok);
    const QMatrix4x4 qr       = qm.inverted(&qok);
    EXPECT_EQ(ok, qok);
    for (int row = 0; row < 4; ++row)
      for (int col = 0; col < 4; ++col) EXPECT_SAME(r(row, col), qr(row, col));
    // and a general matrix
    float g[16];
    for (float &e : g) e = float(in.any(10.0));
    const qtlike::Matrix4x4 gm(g[0], g[1], g[2], g[3], g[4], g[5], g[6], g[7],
                               g[8], g[9], g[10], g[11], g[12], g[13], g[14],
                               g[15]);
    const QMatrix4x4 qgm(g);
    const qtlike::Matrix4x4 gr = gm.inverted(&ok);
    const QMatrix4x4 qgr       = qgm.inverted(&qok);
    EXPECT_EQ(ok, qok);
    for (int row = 0; row < 4; ++row)
      for (int col = 0; col < 4; ++col)
        EXPECT_SAME(gr(row, col), qgr(row, col));
  }
}

TEST(QtLike, PolygonContainsPoint) {
  // quadrilaterals and polygons as the corridor gradient builds them, and
  // points on the pixel grid, on their corners and edges
  Inputs in(9);
  for (int i = 0; i < kRounds / 4; ++i) {
    const int n = in.integer(3, 8);
    qtlike::PolygonF p;
    QPolygonF qp;
    for (int k = 0; k < n; ++k) {
      double x = in.integer(0, 2) == 0 ? double(in.integer(0, 40))
                                       : in.positive(-5, 45);
      double y = in.integer(0, 2) == 0 ? double(in.integer(0, 40))
                                       : in.positive(-5, 45);
      if (k > 0 && in.integer(0, 5) == 0) y = qp.last().y();  // horizontal
      p << qtlike::PointF(x, y);
      qp << QPointF(x, y);
    }
    if (in.integer(0, 4) == 0) {  // explicitly closed
      p << qtlike::PointF(qp.first().x(), qp.first().y());
      qp << qp.first();
    }
    for (int j = -2; j <= 42; j += 2)
      for (int k = -2; k <= 42; k += 2) {
        const qtlike::PointF pt(k, j);
        const QPointF qpt(k, j);
        EXPECT_EQ(p.containsPoint(pt, qtlike::WindingFill),
                  qp.containsPoint(qpt, Qt::WindingFill));
        EXPECT_EQ(p.containsPoint(pt, qtlike::OddEvenFill),
                  qp.containsPoint(qpt, Qt::OddEvenFill));
      }
  }
  EXPECT_FALSE(qtlike::PolygonF().containsPoint(qtlike::PointF(0, 0),
                                                qtlike::WindingFill));
  EXPECT_EQ(int(qtlike::TopLeftCorner), int(Qt::TopLeftCorner));
  EXPECT_EQ(int(qtlike::TopRightCorner), int(Qt::TopRightCorner));
  EXPECT_EQ(int(qtlike::BottomLeftCorner), int(Qt::BottomLeftCorner));
  EXPECT_EQ(int(qtlike::BottomRightCorner), int(Qt::BottomRightCorner));
}

TEST(QtLike, PortNameStrings) {
  // the particle fxs' port names, and what else toInt() could meet
  const char *names[] = {"Texture1", "Control1", "Control12", "Control",
                         "ControlControl3", "Control 7", " Control8 ",
                         "Control+4", "Control-2", "Control3x", "Control0x10",
                         "Control2147483647", "Control2147483648",
                         "Control-2147483648", "Control-2147483649",
                         "Control99999999999", "", "C", "T", "Te", "control5",
                         "Control\t9\n", "Control1 2", "Control+", "Control-"};
  for (const char *n : names) {
    std::string s(n);
    QString q = QString::fromStdString(s);
    EXPECT_EQ(qtlike::startsWith(s, "C"), q.startsWith("C")) << n;
    EXPECT_EQ(qtlike::startsWith(s, "T"), q.startsWith("T")) << n;
    qtlike::removeAll(s, "Control");
    q.replace(QString("Control"), QString(""));
    EXPECT_EQ(s, q.toStdString()) << n;
    EXPECT_EQ(qtlike::toInt(s), q.toInt()) << n;
  }
}
