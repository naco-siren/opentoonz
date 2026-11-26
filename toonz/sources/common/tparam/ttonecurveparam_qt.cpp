// The members of TToneCurveParam that keep QList in their interface (step
// 10g of doc/nexttoonz_core_noqt.md): built with Qt only, they copy to and
// from the std::vector members.

#include "ttonecurveparam.h"

#include <QList>

namespace {
std::vector<TPointD> toVector(const QList<TPointD> &list) {
  return std::vector<TPointD>(list.begin(), list.end());
}
}  // namespace

QList<TPointD> TToneCurveParam::getValue(double frame) const {
  QList<TPointD> points;
  for (const TPointD &p : getPoints(frame)) points.push_back(p);
  return points;
}

void TToneCurveParam::setValue(double frame, const QList<TPointD> &value,
                               bool undoing) {
  setPoints(frame, toVector(value), undoing);
}

void TToneCurveParam::setDefaultValue(const QList<TPointD> &value) {
  setDefaultPoints(toVector(value));
}

void TToneCurveParam::addValue(double frame, const QList<TPointD> &value,
                               int index) {
  addPoints(frame, toVector(value), index);
}
