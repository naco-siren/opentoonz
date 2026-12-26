#pragma once

#ifndef OLD_COLORWHEEL_H
#define OLD_COLORWHEEL_H

// The arithmetic and the OpenGL drawing of HexagonalColorWheel
// (toonzqt/styleeditor.cpp) as they were before step 8 of
// doc/nexttoonz_phase3_canvas.md, to compare with.

#include "tgl.h"

#include "toonz/viewer/colorwheel.h"

#include <QColor>
#include <QLineF>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

namespace Old {

class ColorWheelWindow {
  QPointF m_wheelPosition;
  float m_triEdgeLen, m_triHeight;
  QPointF m_wp[7], m_leftp[3];

public:
  ColorWheel::Color m_color;

  void resize(int w, int h) {
    float d                 = (w - 5.0f) / 2.5f;
    bool isHorizontallyLong = ((d * 1.732f) < h) ? false : true;

    if (isHorizontallyLong) {
      m_triEdgeLen = (float)h / 1.732f;
      m_triHeight  = (float)h / 2.0f;
      m_wheelPosition.setX(((float)w - (m_triEdgeLen * 2.5f + 5.0f)) / 2.0f);
      m_wheelPosition.setY(0.0f);
    } else {
      m_triEdgeLen = d;
      m_triHeight  = m_triEdgeLen * 0.866f;
      m_wheelPosition.setX(0.0f);
      m_wheelPosition.setY(((float)h - (m_triHeight * 2.0f)) / 2.0f);
    }

    // set all vertices positions
    m_wp[0].setX(m_triEdgeLen);
    m_wp[0].setY(m_triHeight);
    m_wp[1].setX(m_triEdgeLen * 0.5f);
    m_wp[1].setY(0.0f);
    m_wp[2].setX(0.0f);
    m_wp[2].setY(m_triHeight);
    m_wp[3].setX(m_triEdgeLen * 0.5f);
    m_wp[3].setY(m_triHeight * 2.0f);
    m_wp[4].setX(m_triEdgeLen * 1.5f);
    m_wp[4].setY(m_triHeight * 2.0f);
    m_wp[5].setX(m_triEdgeLen * 2.0f);
    m_wp[5].setY(m_triHeight);
    m_wp[6].setX(m_triEdgeLen * 1.5f);
    m_wp[6].setY(0.0f);

    m_leftp[0].setX(m_wp[6].x() + 5.0f);
    m_leftp[0].setY(0.0f);
    m_leftp[1].setX(m_leftp[0].x() + m_triEdgeLen);
    m_leftp[1].setY(m_triHeight * 2.0f);
    m_leftp[2].setX(m_leftp[1].x());
    m_leftp[2].setY(0.0f);
  }

  void paint() {
    float v = (float)m_color.value / 100.0f;

    glPushMatrix();

    // draw hexagonal color wheel
    glTranslatef(m_wheelPosition.rx(), m_wheelPosition.ry(), 0.0f);
    glBegin(GL_TRIANGLE_FAN);
    glColor3f(v, v, v);
    glVertex2f(m_wp[0].x(), m_wp[0].y());

    glColor3f(0.0f, v, 0.0f);
    glVertex2f(m_wp[1].x(), m_wp[1].y());
    glColor3f(0.0f, v, v);
    glVertex2f(m_wp[2].x(), m_wp[2].y());
    glColor3f(0.0f, 0.0f, v);
    glVertex2f(m_wp[3].x(), m_wp[3].y());
    glColor3f(v, 0.0f, v);
    glVertex2f(m_wp[4].x(), m_wp[4].y());
    glColor3f(v, 0.0f, 0.0f);
    glVertex2f(m_wp[5].x(), m_wp[5].y());
    glColor3f(v, v, 0.0f);
    glVertex2f(m_wp[6].x(), m_wp[6].y());
    glColor3f(0.0f, v, 0.0f);
    glVertex2f(m_wp[1].x(), m_wp[1].y());
    glEnd();

    QColor leftCol = QColor().fromHsv(m_color.hue, 255, 255);

    // draw triangle color picker
    glBegin(GL_TRIANGLES);
    glColor3f(leftCol.redF(), leftCol.greenF(), leftCol.blueF());
    glVertex2f(m_leftp[0].x(), m_leftp[0].y());
    glColor3f(0.0f, 0.0f, 0.0f);
    glVertex2f(m_leftp[1].x(), m_leftp[1].y());
    glColor3f(1.0f, 1.0f, 1.0f);
    glVertex2f(m_leftp[2].x(), m_leftp[2].y());
    glEnd();

    // draw small quad at current color position
    drawCurrentColorMark();

    glPopMatrix();
  }

  void drawCurrentColorMark() {
    int h;
    float s, v;

    // show hue in a counterclockwise fashion
    h = 360 - m_color.hue;

    s = (float)m_color.saturation / 100.0f;
    v = (float)m_color.value / 100.0f;

    // d is a distance from a center of the wheel
    float d, phi;
    phi = (float)(h % 60 - 30) / 180.0f * 3.1415f;
    d   = s * m_triHeight / cosf(phi);

    // set marker color
    if (v > 0.4f)
      glColor3f(0.0f, 0.0f, 0.0f);
    else
      glColor3f(1.0f, 1.0f, 1.0f);

    // draw marker (in the wheel)
    glPushMatrix();
    glTranslatef(m_wp[0].x(), m_wp[0].y(), 0.1f);
    glRotatef(h, 0.0, 0.0, 1.0);
    glTranslatef(d, 0.0f, 0.0f);
    glRotatef(-h, 0.0, 0.0, 1.0);
    glBegin(GL_LINE_LOOP);
    glVertex2f(-3, -3);
    glVertex2f(3, -3);
    glVertex2f(3, 3);
    glVertex2f(-3, 3);
    glEnd();
    glPopMatrix();

    // draw marker (in the triangle)
    glPushMatrix();
    glTranslatef(m_leftp[1].x(), m_leftp[1].y(), 0.1f);
    glTranslatef(-m_triEdgeLen * v * s, -m_triHeight * v * 2.0f, 0.0f);
    glBegin(GL_LINE_LOOP);
    glVertex2f(-3, -3);
    glVertex2f(3, -3);
    glVertex2f(3, 3);
    glVertex2f(-3, 3);
    glEnd();
    glPopMatrix();
  }

  ColorWheel::Part partAt(const QPoint &curPos) {
    QPolygonF wheelPolygon;
    // in the case of the wheel
    wheelPolygon << m_wp[1] << m_wp[2] << m_wp[3] << m_wp[4] << m_wp[5]
                 << m_wp[6];
    wheelPolygon.translate(m_wheelPosition);
    if (wheelPolygon.toPolygon().containsPoint(curPos, Qt::OddEvenFill)) {
      return ColorWheel::Part::Wheel;
    }

    wheelPolygon.clear();
    // in the case of the triangle
    wheelPolygon << m_leftp[0] << m_leftp[1] << m_leftp[2];
    wheelPolygon.translate(m_wheelPosition);
    if (wheelPolygon.toPolygon().containsPoint(curPos, Qt::OddEvenFill)) {
      return ColorWheel::Part::Triangle;
    }
    return ColorWheel::Part::None;
  }

  void clickLeftWheel(const QPoint &pos) {
    QLineF p(m_wp[0] + m_wheelPosition, QPointF(pos));
    QLineF horizontal(0, 0, 1, 0);
    float theta =
        (p.dy() >= 0) ? horizontal.angleTo(p) : 360 - p.angleTo(horizontal);
    float phi = theta;
    while (phi >= 60.0f) phi -= 60.0f;
    phi -= 30.0f;
    // d is a length from center to edge of the wheel when saturation = 100
    float d = m_triHeight / cosf(phi / 180.0f * 3.1415f);

    int h = (int)theta;
    if (h > 359) h = 359;
    // clamping
    int s = (int)(std::min(p.length() / d, 1.0) * 100.0f);

    m_color.hue = h, m_color.saturation = s;
  }

  void clickRightTriangle(const QPoint &pos) {
    int s, v;
    QPointF p = m_leftp[1] + m_wheelPosition - QPointF(pos);
    if (p.ry() <= 0.0f) {
      s = 0;
      v = 0;
    } else {
      float v_ratio = std::min((float)(p.ry() / (m_triHeight * 2.0f)), 1.0f);
      float s_f     = p.rx() / (m_triEdgeLen * v_ratio);
      v             = (int)(v_ratio * 100.0f);
      s             = (int)(std::min(std::max(s_f, 0.0f), 1.0f) * 100.0f);
    }
    m_color.saturation = s, m_color.value = v;
  }
};

}  // namespace Old

#endif
