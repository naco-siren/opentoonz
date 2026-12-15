#pragma once

#ifndef TTONECURVEPARAM_H
#define TTONECURVEPARAM_H

#include "tcommon.h"
#include "tparamset.h"
#include "tstroke.h"
#include "tnotanimatableparam.h"

#include <vector>

// QList in the members that keep the old interface: they are defined in
// ttonecurveparam_qt.cpp, built with Qt only (step 10g of
// doc/nexttoonz_core_noqt.md); the core works with the std::vector ones.
template <typename T>
class QList;

#ifdef _MSC_VER
#pragma warning(disable : 4251)
#endif

#undef DVAPI
#undef DVVAR
#ifdef TPARAM_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//---------------------------------------------------------

class DVAPI TToneCurveParam final : public TParam {
  PERSIST_DECLARATION(TToneCurveParam)

  TParamSetP m_rgbaParamSet;
  TParamSetP m_rgbParamSet;
  TParamSetP m_rParamSet;
  TParamSetP m_gParamSet;
  TParamSetP m_bParamSet;
  TParamSetP m_aParamSet;

  TBoolParamP m_isLinear;

  enum ToneChannel { RGBA = 0, RGB, Red, Green, Blue, Alpha } m_toneChannel;

public:
  TToneCurveParam();
  TToneCurveParam(const TToneCurveParam &src);
  ~TToneCurveParam() {}

  TParamSetP getParamSet(ToneChannel channel) const;
  TParamSetP getCurrentParamSet() const;
  TBoolParamP getIsLinearParam() const { return m_isLinear; }

  void setCurrentChannel(ToneChannel channel);
  ToneChannel getCurrentChannel() const { return m_toneChannel; }

  TParam *clone() const override { return new TToneCurveParam(*this); }
  void copy(TParam *src) override;

  void addObserver(TParamObserver *) override;
  void removeObserver(TParamObserver *) override;

  std::vector<TPointD> getPoints(double frame) const;
  // These two take only as many points as the curve has; others are ignored.
  void setPoints(double frame, const std::vector<TPointD> &value,
                 bool undoing = false);
  void setDefaultPoints(const std::vector<TPointD> &value);

  // with Qt only (ttonecurveparam_qt.cpp)
  QList<TPointD> getValue(double frame) const;
  void setValue(double frame, const QList<TPointD> &value,
                bool undoing = false);
  void setDefaultValue(const QList<TPointD> &value);

  bool isLinear() const;
  void setIsLinear(bool isLinear);

  void addPoints(double frame, const std::vector<TPointD> &value, int index);
  void addValue(double frame, const QList<TPointD> &value,
                int index);  // with Qt only
  void removeValue(double frame, int index);

  //  virtual void enableNotification(bool on) {}
  //  virtual bool isNotificationEnabled() const { return true;}

  std::string getValueAlias(double frame, int precision) override;

  bool isAnimatable() const override { return true; };
  bool isKeyframe(double frame) const override;
  void deleteKeyframe(double frame) override;
  void clearKeyframes() override;
  void assignKeyframe(double frame, const TSmartPointerT<TParam> &src,
                      double srcFrame, bool changedOnly = false) override;

  void getKeyframes(std::set<double> &frames) const override;
  bool hasKeyframes() const override;
  int getNextKeyframe(double frame) const override;
  int getPrevKeyframe(double frame) const override;
  double keyframeIndexToFrame(int index) const override;

  void loadData(TIStream &is) override;
  void saveData(TOStream &os) override;
};

#ifdef _WIN32
template class DVAPI TSmartPointerT<TToneCurveParam>;
template class DVAPI TDerivedSmartPointerT<TToneCurveParam, TParam>;
#endif

class DVAPI TToneCurveParamP final
    : public TDerivedSmartPointerT<TToneCurveParam, TParam> {
public:
  TToneCurveParamP() {}
  TToneCurveParamP(TToneCurveParam *p)
      : TDerivedSmartPointerT<TToneCurveParam, TParam>(p) {}
  TToneCurveParamP(const TParamP &p)
      : TDerivedSmartPointerT<TToneCurveParam, TParam>(p) {}
  operator TParamP() const { return TParamP(m_pointer); }
};

#endif
