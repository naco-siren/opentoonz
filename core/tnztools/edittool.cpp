

#include "edittool.h"
#include "tools/tool.h"
#include "tools/cursors.h"
#include "tproperty.h"
#include "toonz/stageobjectutil.h"
#include "tstroke.h"
#include "tenv.h"

#include "toonz/tstageobjecttree.h"
#include "toonz/tstageobjectspline.h"
#include "toonz/toonzscene.h"
#include "toonz/txshcolumn.h"
#include "toonz/stage.h"
#include "toonz/tcamera.h"
#include "toonz/preferences.h"

#include "tools/toolhandlecore.h"
#include "toonz/tcolumnhandlecore.h"
#include "toonz/tframehandlecore.h"
#include "toonz/tobjecthandlecore.h"
#include "toonz/txsheethandlecore.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/tfxhandlecore.h"
#include "toonz/tstageobjectcmd.h"

#include "edittoolgadgets.h"

#include <algorithm>

//=============================================================================
// Scale Constraints
//-----------------------------------------------------------------------------

namespace ScaleConstraints {
enum { None = 0, AspectRatio, Mass };
}

TEnv::IntVar LockCenterX("EditToolLockCenterX", 0);
TEnv::IntVar LockCenterY("EditToolLockCenterY", 0);
TEnv::IntVar LockPositionX("EditToolLockPositionX", 0);
TEnv::IntVar LockPositionY("EditToolLockPositionY", 0);
TEnv::IntVar LockRotation("EditToolLockRotation", 0);
TEnv::IntVar LockShearH("EditToolLockShearH", 0);
TEnv::IntVar LockShearV("EditToolLockShearV", 0);
TEnv::IntVar LockScaleH("EditToolLockScaleH", 0);
TEnv::IntVar LockScaleV("EditToolLockScaleV", 0);
TEnv::IntVar LockGlobalScale("EditToolLockGlobalScale", 0);

TEnv::IntVar ShowEWNSposition("EditToolShowEWNSposition", 1);
TEnv::IntVar ShowZposition("EditToolShowZposition", 1);
TEnv::IntVar ShowSOposition("EditToolShowSOposition", 1);
TEnv::IntVar ShowRotation("EditToolShowRotation", 1);
TEnv::IntVar ShowGlobalScale("EditToolShowGlobalScale", 1);
TEnv::IntVar ShowHVscale("EditToolShowHVscale", 1);
TEnv::IntVar ShowShear("EditToolShowShear", 0);
TEnv::IntVar ShowCenterPosition("EditToolShowCenterPosition", 0);
TEnv::StringVar Active("EditToolActiveAxis", "Position");

//=============================================================================
namespace {
//-----------------------------------------------------------------------------

using EditToolGadgets::DragTool;

// Keep fixed-size labels visible until the handle drops below 5%.
constexpr double MinTextVisibilityScale = 0.05;

//=============================================================================
// DragCenterTool
//-----------------------------------------------------------------------------

class DragCenterTool final : public DragTool {
  TStageObjectId m_objId;
  int m_frame;

  bool m_lockCenterX;
  bool m_lockCenterY;

  TPointD m_firstPos;
  TPointD m_oldCenter;
  TPointD m_center;
  TAffine m_affine;

public:
  DragCenterTool(bool lockCenterX, bool lockCenterY)
      : m_objId(
            TTool::getApplication()->getCurrentTool()->getTool()->getObjectId())
      , m_frame(
            TTool::getApplication()->getCurrentTool()->getTool()->getFrame())
      , m_lockCenterX(lockCenterX)
      , m_lockCenterY(lockCenterY) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockCenterX && m_lockCenterY) return;
    TXsheet *xsh =
        TTool::getApplication()->getCurrentTool()->getTool()->getXsheet();
    m_center = m_oldCenter = xsh->getCenter(m_objId, m_frame);
    m_firstPos             = pos;
    m_affine               = xsh->getPlacement(m_objId, m_frame).inv() *
               xsh->getParentPlacement(m_objId, m_frame);
    m_affine.a13 = m_affine.a23 = 0;
  }

  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockCenterX && m_lockCenterY) return;
    double factor = 1.0 / Stage::inch;
    // precise control with pressing Alt key
    if (e.isAltPressed()) factor *= 0.1;
    TPointD delta = pos - m_firstPos;
    if (m_lockCenterX)
      delta = TPointD(0.0, delta.y);
    else if (m_lockCenterY)
      delta = TPointD(delta.x, 0.0);
    m_center = m_oldCenter + (m_affine * delta) * factor;
    TTool::getApplication()
        ->getCurrentTool()
        ->getTool()
        ->getXsheet()
        ->setCenter(m_objId, m_frame, m_center);
  }
  void leftButtonUp(const TPointD &pos, const TMouseEvent &) override {
    if (m_firstPos == pos) return;
    leftButtonUp();
  }
  void leftButtonUp() override {
    if (m_lockCenterX && m_lockCenterY) return;
    UndoStageObjectCenterMove *undo =
        new UndoStageObjectCenterMove(m_objId, m_frame, m_oldCenter, m_center);
    TTool::Application *app = TTool::getApplication();
    undo->setObjectHandle(app->getCurrentObject());
    undo->setXsheetHandle(app->getCurrentXsheet());
    TUndoManager::manager()->add(undo);
  }
};

//=============================================================================
// DragChannelTool
//-----------------------------------------------------------------------------

class DragChannelTool : public DragTool {
protected:
  TStageObjectValues m_before, m_after;
  bool m_globalKeyframesEnabled;

  bool m_isStarted;
  TPointD m_firstPos;

public:
  DragChannelTool(TStageObject::Channel a0, bool globalKeyframesEnabled)
      : m_globalKeyframesEnabled(globalKeyframesEnabled)
      , m_isStarted(false)
      , m_firstPos() {
    TTool::Application *app = TTool::getApplication();
    m_before.setFrameHandle(app->getCurrentFrame());
    m_before.setObjectHandle(app->getCurrentObject());
    m_before.setXsheetHandle(app->getCurrentXsheet());
    m_before.add(a0);
    if (m_globalKeyframesEnabled) {
      m_before.add(TStageObject::T_Angle);
      m_before.add(TStageObject::T_X);
      m_before.add(TStageObject::T_Y);
      m_before.add(TStageObject::T_Z);
      m_before.add(TStageObject::T_SO);
      m_before.add(TStageObject::T_ScaleX);
      m_before.add(TStageObject::T_ScaleY);
      m_before.add(TStageObject::T_Scale);
      m_before.add(TStageObject::T_Path);
      m_before.add(TStageObject::T_ShearX);
      m_before.add(TStageObject::T_ShearY);
    }
    m_after = m_before;
  }
  DragChannelTool(TStageObject::Channel a0, TStageObject::Channel a1,
                  bool globalKeyframesEnabled)
      : m_globalKeyframesEnabled(globalKeyframesEnabled)
      , m_isStarted(false)
      , m_firstPos() {
    TTool::Application *app = TTool::getApplication();
    m_before.setFrameHandle(app->getCurrentFrame());
    m_before.setObjectHandle(app->getCurrentObject());
    m_before.setXsheetHandle(app->getCurrentXsheet());
    m_before.add(a0);
    m_before.add(a1);
    if (m_globalKeyframesEnabled) {
      m_before.add(TStageObject::T_Angle);
      m_before.add(TStageObject::T_X);
      m_before.add(TStageObject::T_Y);
      m_before.add(TStageObject::T_Z);
      m_before.add(TStageObject::T_SO);
      m_before.add(TStageObject::T_ScaleX);
      m_before.add(TStageObject::T_ScaleY);
      m_before.add(TStageObject::T_Scale);
      m_before.add(TStageObject::T_Path);
      m_before.add(TStageObject::T_ShearX);
      m_before.add(TStageObject::T_ShearY);
    }
    m_after = m_before;
  }

  void enableGlobalKeyframes(bool enabled) override {
    m_globalKeyframesEnabled = enabled;
  }

  void start() {
    m_isStarted = true;
    m_before.updateValues();
    m_after = m_before;
  }

  TPointD getCenter() {
    TTool *tool          = TTool::getApplication()->getCurrentTool()->getTool();
    TStageObjectId objId = tool->getObjectId();
    int frame            = tool->getFrame();
    TXsheet *xsh         = tool->getXsheet();
    return xsh->getParentPlacement(objId, frame).inv() *
           xsh->getPlacement(objId, frame) *
           (Stage::inch * xsh->getCenter(objId, frame));
  }

  double getOldValue(int index) const { return m_before.getValue(index); }
  double getValue(int index) const { return m_after.getValue(index); }
  void setValue(double v) {
    m_after.setValue(v);
    m_after.applyValues();
  }
  void setValues(double v0, double v1) {
    m_after.setValues(v0, v1);
    m_after.applyValues();
  }

  void leftButtonUp(const TPointD &pos, const TMouseEvent &) override {
    if (m_firstPos == pos) return;
    leftButtonUp();
  }
  void leftButtonUp() override {
    if (!m_isStarted)
      return;
    else
      m_isStarted = false;

    TTool::Application *app   = TTool::getApplication();
    UndoStageObjectMove *undo = new UndoStageObjectMove(m_before, m_after);
    undo->setObjectHandle(app->getCurrentObject());
    TUndoManager::manager()->add(undo);
    app->getCurrentScene()->setDirtyFlag(true);
  }
};

//=============================================================================
// DragPositionTool
//-----------------------------------------------------------------------------

class DragPositionTool final : public DragChannelTool {
  bool m_lockPositionX;
  bool m_lockPositionY;

public:
  DragPositionTool(bool lockPositionX, bool lockPositionY,
                   bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_X, TStageObject::T_Y,
                        globalKeyframesEnabled)
      , m_lockPositionX(lockPositionX)
      , m_lockPositionY(lockPositionY) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockPositionX && m_lockPositionY) return;
    start();
    m_firstPos = pos;
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockPositionX && m_lockPositionY) return;
    TPointD delta = pos - m_firstPos;
    if (m_lockPositionX)
      delta = TPointD(0, delta.y);
    else if (m_lockPositionY)
      delta = TPointD(delta.x, 0);

    if (e.isShiftPressed()) {
      if (fabs(delta.x) > fabs(delta.y))
        delta.y = 0;
      else
        delta.x = 0;
    }
    double factor = 1.0 / Stage::inch;
    // precise control with pressing Alt key
    if (e.isAltPressed()) factor *= 0.1;
    setValues(getOldValue(0) + delta.x * factor,
              getOldValue(1) + delta.y * factor);
  }
};

//=============================================================================
// DragSplinePositionTool
//-----------------------------------------------------------------------------

class DragSplinePositionTool final : public DragChannelTool {
  const TStroke *m_spline;
  std::vector<double> m_lengthAtCPs;
  double m_offset;
  double m_splineLength;
  double m_tolerance;

public:
  DragSplinePositionTool(const TStroke *spline, bool globalKeyframesEnabled,
                         double pixelSize)
      : DragChannelTool(TStageObject::T_Path, globalKeyframesEnabled)
      , m_spline(spline)
      , m_offset(0.0)
      , m_splineLength(0)
      , m_tolerance(pixelSize * 10.0) {}

  double getLengthAtPos(const TPointD &pos) const {
    assert(m_spline);
    double t = m_spline->getW(pos);
    return m_spline->getLength(t);
    /*
double length = m_spline->getLength();
if(length>0) return 100 * m_spline->getLength(t) / length;
else return 0.0;
*/
  }

  double paramValueToLength(double s) const {
    return s * m_splineLength * 0.01;
  }
  double lengthToParamValue(double len) const {
    if (m_splineLength > 0)
      return 100 * len / m_splineLength;
    else
      return 0.0;
  }

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    m_firstPos = pos;
    start();
    assert(m_spline);
    m_splineLength = m_spline->getLength();
    m_lengthAtCPs.clear();
    int n = m_spline->getControlPointCount();
    for (int i = 0; i < n; i += 4)
      m_lengthAtCPs.push_back(m_spline->getLengthAtControlPoint(i));

    m_offset = paramValueToLength(getOldValue(0)) - getLengthAtPos(pos);
  }

  bool snapLengthToControlPoint(double &len) const {
    int n = (int)m_lengthAtCPs.size();
    if (n <= 0) return false;
    double cpLen = len;
    int k        = 0;
    while (k < n && m_lengthAtCPs[k] <= len) k++;
    if (k >= n) {
      // len is >= all CP lengths. The closest is the last
      cpLen = m_lengthAtCPs.back();
    } else if (k == 0) {
      // len is < all CP lengths. the closest is the first
      cpLen = m_lengthAtCPs.front();
    } else {
      // m_lengthAtCPs[k-1]<=len && len < m_lengthAtCPs[k]
      double cpLen0 = m_lengthAtCPs[k - 1];
      double cpLen1 = m_lengthAtCPs[k];
      assert(cpLen0 <= len && len < cpLen1);
      cpLen = (len - cpLen0 < cpLen1 - len) ? cpLen0 : cpLen1;
    }
    if (fabs(cpLen - len) < m_tolerance) {
      len = cpLen;
      return true;
    } else
      return false;
  }

  void leftButtonDrag(const TPointD &pos, const TMouseEvent &) override {
    double len = tcrop(getLengthAtPos(pos) + m_offset, 0.0, m_splineLength);
    snapLengthToControlPoint(len);
    setValue(lengthToParamValue(len));
  }
};

//=============================================================================
// DragRotationTool
//-----------------------------------------------------------------------------

class DragRotationTool final : public DragChannelTool {
  TPointD m_lastPos;
  TPointD m_center;
  bool m_lockRotation;

public:
  DragRotationTool(bool lockRotation, bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_Angle, globalKeyframesEnabled)
      , m_lockRotation(lockRotation) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockRotation) return;
    m_firstPos = pos;
    m_lastPos  = pos;
    m_center   = getCenter();
    start();
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockRotation) return;
    TPointD a = m_lastPos - m_center;
    TPointD b = pos - m_center;
    m_lastPos = pos;
    /*
if(cameraFlag)
{
// m_viewer->updateViewMatrix();
b = m_viewer->mouseToTool(gb) - m_curCenter;
a = m_viewer->mouseToTool(gc) - m_curCenter;
}
*/

    double a2 = norm2(a), b2 = norm2(b);
    const double eps = 1e-8;
    if (a2 < eps || b2 < eps) return;

    double dang = asin(cross(a, b) / sqrt(a2 * b2)) * M_180_PI;
    // precise control with pressing Alt key
    if (e.isAltPressed()) dang *= 0.1;
    setValue(getValue(0) + dang);
  }
};

//=============================================================================
// DragIsotropicScaleTool
//-----------------------------------------------------------------------------

class DragIsotropicScaleTool final : public DragChannelTool {
  TPointD m_center;
  double m_r0;
  bool m_lockGlobalScale;

public:
  DragIsotropicScaleTool(bool lockGlobalScale, bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_Scale, globalKeyframesEnabled)
      , m_lockGlobalScale(lockGlobalScale)
      , m_r0(0) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockGlobalScale) return;
    m_firstPos = pos;
    m_center   = getCenter();
    start();
    m_r0 = norm(m_firstPos - m_center);
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockGlobalScale) return;
    if (m_r0 < 0.001) return;

    // TPointD a = m_firstPos - m_center;
    double r1 = norm(pos - m_center);
    if (r1 < 0.0001) return;
    // precise control with pressing Alt key
    if (e.isAltPressed()) r1 = m_r0 + (r1 - m_r0) * 0.1;
    setValue(getOldValue(0) * r1 / m_r0);
  }
};

//=============================================================================
// DragScaleTool
//-----------------------------------------------------------------------------

class DragScaleTool final : public DragChannelTool {
  TPointD m_center;
  int m_constraint;

  bool m_lockScaleH;
  bool m_lockScaleV;

public:
  DragScaleTool(int constraint, bool lockScaleH, bool lockScaleV,
                bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_ScaleX, TStageObject::T_ScaleY,
                        globalKeyframesEnabled)
      , m_constraint(constraint)
      , m_lockScaleH(lockScaleH)
      , m_lockScaleV(lockScaleV) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockScaleH && m_lockScaleV) return;
    m_firstPos = pos;
    m_center   = getCenter();
    start();
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockScaleH && m_lockScaleV) return;
    TPointD center = m_center + TPointD(40, 40);
    TPointD a      = m_firstPos - center;
    TPointD b      = pos - center;

    const double eps = 1e-8;
    if (norm2(a) < eps || norm2(b) < eps) return;

    double fx = b.x / a.x;
    if (fabs(fx) > 1) fx = tsign(fx) * sqrt(std::abs(fx));
    double fy = b.y / a.y;
    if (fabs(fy) > 1) fy = tsign(fy) * sqrt(std::abs(fy));

    int constraint = m_constraint;
    if (constraint == ScaleConstraints::None && e.isShiftPressed())
      constraint = ScaleConstraints::AspectRatio;

    if (constraint == ScaleConstraints::AspectRatio) {
      TPointD c = pos - m_firstPos;
      if (fabs(c.x) > fabs(c.y))
        fy = fx;
      else
        fx = fy;
    } else if (constraint == ScaleConstraints::Mass) {
      double bxay = b.x * a.y;
      double byax = b.y * a.x;
      if (fabs(bxay) < eps || fabs(byax) < eps) return;
      fx = bxay / byax;
      fy = byax / bxay;
    }
    if (fabs(fx) > eps && fabs(fy) > eps) {
      double oldv0 = getOldValue(0);
      double oldv1 = getOldValue(1);
      if (fabs(oldv0) < 0.001) oldv0 = 0.001;
      if (fabs(oldv1) < 0.001) oldv1 = 0.001;
      // precise control with pressing Alt key
      if (e.isAltPressed()) {
        fx = 1.0 + (fx - 1.0) * 0.1;
        fy = 1.0 + (fy - 1.0) * 0.1;
      }
      double valueX = oldv0 * fx;
      double valueY = oldv1 * fy;
      if (m_lockScaleH)
        valueX = oldv0;
      else if (m_lockScaleV)
        valueY = oldv1;

      setValues(valueX, valueY);
    }
  }
};

//=============================================================================
// DragShearTool
//-----------------------------------------------------------------------------

class DragShearTool final : public DragChannelTool {
  TPointD m_center;
  bool m_lockShearH;
  bool m_lockShearV;

public:
  DragShearTool(bool lockShearH, bool lockShearV, bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_ShearX, TStageObject::T_ShearY,
                        globalKeyframesEnabled)
      , m_lockShearH(lockShearH)
      , m_lockShearV(lockShearV) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &) override {
    if (m_lockShearH && m_lockShearV) return;
    m_firstPos = pos;
    m_center   = getCenter();
    start();
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    if (m_lockShearH && m_lockShearV) return;
    TPointD a = m_firstPos - m_center;
    TPointD b = pos - m_center;
    double fx = a.x - b.x;
    double fy = b.y - a.y;

    if (m_lockShearH)
      fx = 0;
    else if (m_lockShearV)
      fy = 0;

    if (e.isShiftPressed()) {
      if (fabs(fx) > fabs(fy))
        fy = 0;
      else
        fx = 0;
    }
    // precise control with pressing Alt key
    if (e.isAltPressed()) {
      fx *= 0.1;
      fy *= 0.1;
    }
    setValues(getOldValue(0) + 0.01 * fx, getOldValue(1) + 0.01 * fy);
  }
};

//=============================================================================
// DragZTool
//-----------------------------------------------------------------------------

class DragZTool final : public DragChannelTool {
  TPointD m_lastPos;
  TToolViewport *m_viewer;
  double m_dz;

public:
  DragZTool(TToolViewport *viewer, bool globalKeyframesEnabled)
      : DragChannelTool(TStageObject::T_Z, globalKeyframesEnabled)
      , m_viewer(viewer) {}

  void leftButtonDown(const TPointD &pos, const TMouseEvent &e) override {
    m_lastPos  = e.m_pos;
    m_firstPos = pos;
    m_dz       = 0;
    start();
  }
  void leftButtonDrag(const TPointD &pos, const TMouseEvent &e) override {
    double dz = m_viewer->projectToZ(e.m_pos - m_lastPos);
    // precise control with pressing Alt key
    if (e.isAltPressed()) dz *= 0.1;
    m_lastPos = e.m_pos;
    if (dz != 0.0) {
      m_dz += dz;
      setValue(getOldValue(0) + m_dz);
    }
  }
};

bool hasVisibleChildColumn(const TStageObject *obj, const TXsheet *xsh) {
  if (!(obj->getId().isColumn())) return false;  // just in case
  TXshColumn *column = xsh->getColumn(obj->getId().getIndex());
  if (!column) return false;
  if (column->isCamstandVisible()) return true;
  for (const auto child : obj->getChildren()) {
    if (hasVisibleChildColumn(child, xsh)) return true;
  }
  return false;
}

//=============================================================================
}  // namespace
//-----------------------------------------------------------------------------

EditTool::EditTool()
    : TTool("T_Edit")
    , m_active(false)
    , m_what(Translation)
    , m_highlightedDevice(None)
    , m_currentScaleFactor(1)
    , m_fxGadgetController(0)
    , m_keyFrameAdded(false)
    , m_scaleConstraint("Scale Constraint:")  // W_ToolOptions_ScaleConstraint
    , m_autoSelect("Auto Select Column")      // W_ToolOptions_AutoSelect
    , m_globalKeyframes("Global Key", false)  // W_ToolsOptions_GlobalKeyframes
    , m_lockCenterX("Lock Center X", false)
    , m_lockCenterY("Lock Center Y", false)
    , m_lockPositionX("Lock Position X", false)
    , m_lockPositionY("Lock Position Y", false)
    , m_lockRotation("Lock Rotation", false)
    , m_lockShearH("Lock Shear H", false)
    , m_lockShearV("Lock Shear V", false)
    , m_lockScaleH("Lock Scale H", false)
    , m_lockScaleV("Lock Scale V", false)
    , m_lockGlobalScale("Lock Global Scale", false)
    , m_showEWNSposition("X and Y Positions", true)
    , m_showZposition("Z Position", true)
    , m_showSOposition("SO", true)
    , m_showRotation("Rotation", true)
    , m_showGlobalScale("Global Scale", true)
    , m_showHVscale("Horizontal and Vertical Scale", true)
    , m_showShear("Shear", true)
    , m_showCenterPosition("Center Position", true)
    , m_dragTool(0)
    , m_firstTime(true)
    , m_activeAxis("Active Axis")
    , m_isAltPressed(false) {
  bind(TTool::AllTargets);
  m_prop.bind(m_scaleConstraint);
  m_prop.bind(m_autoSelect);
  m_prop.bind(m_globalKeyframes);

  m_prop.bind(m_lockCenterX);
  m_prop.bind(m_lockCenterY);
  m_prop.bind(m_lockPositionX);
  m_prop.bind(m_lockPositionY);
  m_prop.bind(m_lockRotation);
  m_prop.bind(m_lockShearH);
  m_prop.bind(m_lockShearV);
  m_prop.bind(m_lockScaleH);
  m_prop.bind(m_lockScaleV);
  m_prop.bind(m_lockGlobalScale);

  m_prop.bind(m_showEWNSposition);
  m_prop.bind(m_showZposition);
  m_prop.bind(m_showSOposition);
  m_prop.bind(m_showRotation);
  m_prop.bind(m_showGlobalScale);
  m_prop.bind(m_showHVscale);
  m_prop.bind(m_showShear);
  m_prop.bind(m_showCenterPosition);

  m_scaleConstraint.addValue(L"None");
  m_scaleConstraint.addValue(L"A/R");
  m_scaleConstraint.addValue(L"Mass");
  m_scaleConstraint.setValue(L"None");

  m_autoSelect.addValue(L"None");
  m_autoSelect.addValue(L"Column");
  m_autoSelect.addValue(L"Pegbar");
  m_autoSelect.setValue(L"None");

  m_globalKeyframes.setId("GlobalKey");
  m_autoSelect.setId("AutoSelect");

  m_prop.bind(m_activeAxis);
  m_activeAxis.addValueWithUINameW(L"Position", L"Position", L"edit_position");
  m_activeAxis.addValueWithUINameW(L"Rotation", L"Rotation", L"edit_rotation");
  m_activeAxis.addValueWithUINameW(L"Scale", L"Scale", L"edit_scale");
  m_activeAxis.addValueWithUINameW(L"Shear", L"Shear", L"edit_shear");
  m_activeAxis.addValueWithUINameW(L"Center", L"Center", L"edit_center");
  m_activeAxis.addValueWithUINameW(L"All", L"All", L"edit_all");
  m_activeAxis.setValue(L"Position");

  m_activeAxis.setId("EditToolActiveAxis");
}

//-----------------------------------------------------------------------------

EditTool::~EditTool() {
  delete m_dragTool;
  delete m_fxGadgetController;
}

//-----------------------------------------------------------------------------

void EditTool::updateTranslation() {
  m_scaleConstraint.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Scale Constraint:")));
  m_scaleConstraint.setItemUINameW(
      L"None", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "None")));
  m_scaleConstraint.setItemUINameW(
      L"A/R", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "A/R")));
  m_scaleConstraint.setItemUINameW(
      L"Mass", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Mass")));

  m_autoSelect.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Auto Select Column")));
  m_autoSelect.setItemUINameW(
      L"None", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "None")));
  m_autoSelect.setItemUINameW(
      L"Column", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Column")));
  m_autoSelect.setItemUINameW(
      L"Pegbar", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Pegbar")));

  m_globalKeyframes.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Global Key")));
  m_lockCenterX.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Center X")));
  m_lockCenterY.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Center Y")));
  m_lockPositionX.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Position X")));
  m_lockPositionY.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Position Y")));
  m_lockRotation.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Rotation")));
  m_lockShearH.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Shear H")));
  m_lockShearV.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Shear V")));
  m_lockScaleH.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Scale H")));
  m_lockScaleV.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Scale V")));
  m_lockGlobalScale.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Lock Global Scale")));
  m_showEWNSposition.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "X and Y Positions")));
  m_showZposition.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Z Position")));
  m_showSOposition.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "SO")));
  m_showRotation.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Rotation")));
  m_showGlobalScale.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Global Scale")));
  m_showHVscale.setUINameW(
      uiText("EditTool",
             QT_TRANSLATE_NOOP("EditTool", "Horizontal and Vertical Scale")));
  m_showShear.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Shear")));
  m_showCenterPosition.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Center Position")));

  m_activeAxis.setUINameW(
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Active Axis")));
  m_activeAxis.setItemUINameW(
      L"Position",
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Position")));
  m_activeAxis.setItemUINameW(
      L"Rotation",
      uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Rotation")));
  m_activeAxis.setItemUINameW(
      L"Scale", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Scale")));
  m_activeAxis.setItemUINameW(
      L"Shear", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Shear")));
  m_activeAxis.setItemUINameW(
      L"Center", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "Center")));
  m_activeAxis.setItemUINameW(
      L"All", uiText("EditTool", QT_TRANSLATE_NOOP("EditTool", "All")));
}

//-----------------------------------------------------------------------------

bool EditTool::doesApply() const {
  TXsheet *xsh = TTool::getApplication()->getCurrentXsheet()->getXsheet();
  assert(xsh);
  TStageObjectId objId =
      TTool::getApplication()->getCurrentObject()->getObjectId();
  if (objId.isColumn()) {
    TXshColumn *column = xsh->getColumn(objId.getIndex());
    if (column && column->getSoundColumn()) return false;
  }
  return true;
}

//-----------------------------------------------------------------------------

bool EditTool::transformEnabled() const {
  // check if the column transformation is enabled
  TXsheet *xsh = getXsheet();
  TStageObjectId objId(getObjectId());
  TStageObject *pegbar = xsh->getStageObject(objId);
  return (!objId.isColumn() || hasVisibleChildColumn(pegbar, xsh));
}

//-----------------------------------------------------------------------------

const TStroke *EditTool::getSpline() const {
  TTool::Application *app    = TTool::getApplication();
  TXsheet *xsh               = app->getCurrentXsheet()->getXsheet();
  TStageObjectId objId       = app->getCurrentObject()->getObjectId();
  TStageObject *pegbar       = xsh->getStageObject(objId);
  TStageObjectSpline *spline = pegbar ? pegbar->getSpline() : 0;
  return spline ? spline->getStroke() : 0;
}

//-----------------------------------------------------------------------------

void EditTool::mouseMove(const TPointD &, const TMouseEvent &e) {
  /*-- return while left dragging --*/
  if (e.isLeftButtonPressed()) return;

  /*-- Pick screen only when the FxGadget is displayed or
       when the "All" axis is selected. --*/
  int selectedDevice = -1;
  if (m_fxGadgetController->hasGadget() || m_activeAxis.getValue() == L"All")
    selectedDevice = pick(e.m_pos);

  if (selectedDevice <= 0) {
    selectedDevice = m_what;
    if (m_what == Translation && e.isCtrlPressed())
      selectedDevice = ZTranslation;
    else if (m_what == ZTranslation &&
             !e.isCtrlPressed()) /*-- Here, it may enter after a Z movement --*/
      selectedDevice = Translation;
    else if (m_what == Scale && e.isCtrlPressed())
      selectedDevice = ScaleXY;
    else if (m_what == ScaleXY && !e.isCtrlPressed())
      selectedDevice = Scale;
  }
  if (selectedDevice != m_highlightedDevice) {
    m_highlightedDevice = selectedDevice;
    m_fxGadgetController->selectById(selectedDevice);
    invalidate();
  }

  // for adding decoration to the cursor while pressing Alt key
  m_isAltPressed = e.isAltPressed();
}

//-----------------------------------------------------------------------------

TPoint ga, gb, gc;
TPoint lastScreenPos;

//-----------------------------------------------------------------------------

void EditTool::leftButtonDown(const TPointD &ppos, const TMouseEvent &e) {
  TPointD pos = ppos;
  /*-- Do nothing for Sound column --*/
  if (!doesApply()) return;

  if (m_activeAxis.getValue() == L"Position")
    if (e.isCtrlPressed())
      m_what = ZTranslation;
    else
      m_what = Translation;
  else if (m_activeAxis.getValue() == L"Scale")
    if (e.isCtrlPressed())
      m_what = ScaleXY;
    else
      m_what = Scale;
  else if (m_activeAxis.getValue() == L"All")
    onEditAllLeftButtonDown(pos, e);

  int scaleConstraint = 0;
  if (m_scaleConstraint.getValue() == L"A/R")
    scaleConstraint = ScaleConstraints::AspectRatio;
  else if (m_scaleConstraint.getValue() == L"Mass")
    scaleConstraint = ScaleConstraints::Mass;

  assert(m_dragTool == 0);

  if (m_highlightedDevice >= 1000) {
    m_dragTool = m_fxGadgetController->createDragTool(m_highlightedDevice);
  }

  if (!m_dragTool && transformEnabled()) {
    switch (m_what) {
    case Center:
      m_dragTool = new DragCenterTool(m_lockCenterX.getValue(),
                                      m_lockCenterY.getValue());
      break;

    case Translation:
      if (const TStroke *spline = getSpline())
        m_dragTool = new DragSplinePositionTool(
            spline, m_globalKeyframes.getValue(), getPixelSize());
      else
        m_dragTool = new DragPositionTool(m_lockPositionX.getValue(),
                                          m_lockPositionY.getValue(),
                                          m_globalKeyframes.getValue());
      break;

    case Rotation:
      m_dragTool = new DragRotationTool(m_lockRotation.getValue(),
                                        m_globalKeyframes.getValue());
      break;

    case Scale:
      m_dragTool = new DragIsotropicScaleTool(m_lockGlobalScale.getValue(),
                                              m_globalKeyframes.getValue());
      break;

    case ScaleXY:
      m_dragTool = new DragScaleTool(scaleConstraint, m_lockScaleH.getValue(),
                                     m_lockScaleV.getValue(),
                                     m_globalKeyframes.getValue());
      break;

    case Shear:
      m_dragTool =
          new DragShearTool(m_lockShearH.getValue(), m_lockShearV.getValue(),
                            m_globalKeyframes.getValue());
      break;
    case ZTranslation:
      m_dragTool = new DragZTool(m_viewer, m_globalKeyframes.getValue());
      break;
    }
  }
  if (m_dragTool) {
    m_dragTool->enableGlobalKeyframes(m_globalKeyframes.getValue());
    TUndoManager::manager()->beginBlock();
    m_dragTool->leftButtonDown(pos, e);
  }
  invalidate();
}

//-----------------------------------------------------------------------------

void EditTool::onEditAllLeftButtonDown(TPointD &pos, const TMouseEvent &e) {
  int selectedDevice = pick(e.m_pos);
  m_what             = selectedDevice >= 0 ? selectedDevice : Translation;

  if (selectedDevice < 0 && m_autoSelect.getValue() != L"None") {
    pos             = getMatrix() * pos;
    int columnIndex = getViewer()->posToColumnIndex(e.m_pos, 5.0, false);
    if (columnIndex >= 0) {
      TStageObjectId id      = TStageObjectId::ColumnId(columnIndex);
      int currentColumnIndex = getColumnIndex();
      TXsheet *xsh           = getXsheet();

      if (m_autoSelect.getValue() == L"Pegbar") {
        TStageObjectId id2 = id;
        while (!id2.isPegbar()) {
          id2 = xsh->getStageObjectParent(id2);
          if (!id2.isColumn() && !id2.isPegbar()) break;
        }
        if (id2.isPegbar()) id = id2;
      }
      if (id.isColumn()) {
        if (columnIndex >= 0 && columnIndex != currentColumnIndex) {
          if (e.isShiftPressed()) {
            TXsheetHandleCore *xshHandle =
                TTool::getApplication()->getCurrentXsheet();
            TStageObjectId curColId =
                TStageObjectId::ColumnId(currentColumnIndex);
            TStageObjectId colId = TStageObjectId::ColumnId(columnIndex);
            TStageObjectCmd::setParent(curColId, colId, "", xshHandle);
            m_what = None;
            xshHandle->notifyXsheetChanged();
          } else {
            TXshColumn *column = xsh->getColumn(columnIndex);
            if (!column || !column->isLocked()) {
              TTool::getApplication()->getCurrentColumn()->setColumnIndex(
                  columnIndex);
              updateMatrix();
            }
          }
        }
      } else {
        TTool::getApplication()->getCurrentObject()->setObjectId(id);
        updateMatrix();
      }
    }
    pos = getMatrix().inv() * pos;
  }
}

//-----------------------------------------------------------------------------

void EditTool::leftButtonDrag(const TPointD &pos, const TMouseEvent &e) {
  if (!m_dragTool) return;
  m_dragTool->leftButtonDrag(pos, e);
  TTool::getApplication()->getCurrentObject()->notifyObjectIdChanged(true);
  invalidate();
}

//-----------------------------------------------------------------------------

void EditTool::leftButtonUp(const TPointD &pos, const TMouseEvent &e) {
  if (m_dragTool) {
    m_dragTool->leftButtonUp(pos, e);
    TUndoManager::manager()->endBlock();
    delete m_dragTool;
    m_dragTool = 0;
    TTool::getApplication()->getCurrentObject()->notifyObjectIdChanged(false);
  }
  m_keyFrameAdded = false;
}

//-----------------------------------------------------------------------------

bool EditTool::keyDown(const TKeyEvent &event) {
  if (!doesApply() || m_dragTool || getSpline() ||
      (m_activeAxis.getValue() != L"Position" &&
       m_activeAxis.getValue() != L"All"))
    return false;

  TPointD delta;
  switch (event.key()) {
  case TKeyEvent::Key_Up:
    delta.y = 1.0;
    break;
  case TKeyEvent::Key_Down:
    delta.y = -1.0;
    break;
  case TKeyEvent::Key_Left:
    delta.x = -1.0;
    break;
  case TKeyEvent::Key_Right:
    delta.x = 1.0;
    break;
  default:
    return false;
  }

  if (event.isShiftPressed()) delta *= 10.0;

  TMouseEvent mouseEvent;
  DragPositionTool dragTool(m_lockPositionX.getValue(),
                            m_lockPositionY.getValue(),
                            m_globalKeyframes.getValue());
  TUndoManager::manager()->beginBlock();
  dragTool.leftButtonDown(TPointD(), mouseEvent);
  dragTool.leftButtonDrag(delta, mouseEvent);
  dragTool.leftButtonUp();
  TUndoManager::manager()->endBlock();
  TTool::getApplication()->getCurrentObject()->notifyObjectIdChanged(false);
  invalidate();
  return true;
}

//-----------------------------------------------------------------------------
namespace {
//-----------------------------------------------------------------------------

void drawArrow(TToolPainter &painter, double r, bool filled) {
  double z0 = 0.25 * r;
  double z1 = 2 * r;
  double z2 = 4 * r;
  double x0 = r;
  double x1 = 2 * r;

  // it stands up from the plane
  const TPointD depth = painter.depth();
  const auto at       = [&](double x, double z) {
    painter.vertex(TPointD(x, 0) + z * depth);
  };

  if (filled) {
    painter.begin(TToolPainter::Polygon);
    at(x1, z2);
    at(-x1, z2);
    at(-x1, -z2);
    at(x1, -z2);
    at(x1, z2);
    painter.end();
  } else {
    painter.begin(TToolPainter::LineStrip);
    at(x0, z0);
    at(x0, z1);
    at(x1, z1);
    at(0, z2);
    at(-x1, z1);
    at(-x0, z1);
    at(-x0, z0);
    at(-x0, z0);
    painter.end();

    painter.begin(TToolPainter::LineStrip);
    at(x0, -z0);
    at(x0, -z1);
    at(x1, -z1);
    at(0, -z2);
    at(-x1, -z1);
    at(-x0, -z1);
    at(-x0, -z0);
    at(-x0, -z0);
    painter.end();
  }
}

//-----------------------------------------------------------------------------

void drawCameraIcon(TToolPainter &painter) {
  painter.begin(TToolPainter::LineStrip);
  painter.vertex(5, 0);
  painter.vertex(16, 0);
  painter.vertex(16, 3);
  painter.vertex(16, 3);
  painter.vertex(22, 0);
  painter.vertex(22, 9);
  painter.vertex(16, 6);
  painter.vertex(16, 9);
  painter.vertex(14, 9);
  painter.vertex(16, 11);
  painter.vertex(16, 14);
  painter.vertex(14, 16);
  painter.vertex(11, 16);
  painter.vertex(9, 14);
  painter.vertex(9, 11);
  painter.vertex(11, 9);
  painter.vertex(7, 9);
  painter.vertex(7, 11);
  painter.vertex(5, 13);
  painter.vertex(2, 13);
  painter.vertex(0, 11);
  painter.vertex(0, 8);
  painter.vertex(2, 6);
  painter.vertex(5, 6);
  painter.vertex(5, 0);
  painter.end();
}

void drawZArrow(TToolPainter &painter) {
  /*-- Arrow --*/
  painter.begin(TToolPainter::LineLoop);
  painter.vertex(0, 3);
  painter.vertex(2, 2);
  painter.vertex(1, 2);
  painter.vertex(2, -3);
  painter.vertex(4, -3);
  painter.vertex(0, -6);
  painter.vertex(-4, -3);
  painter.vertex(-2, -3);
  painter.vertex(-1, 2);
  painter.vertex(-2, 2);
  painter.end();
  /*-- Letter Z --*/
  painter.begin(TToolPainter::LineStrip);
  painter.vertex(3, 4);
  painter.vertex(5, 4);
  painter.vertex(3, 1);
  painter.vertex(5, 1);
  painter.end();
}

//-----------------------------------------------------------------------------
}  // namespace

//-----------------------------------------------------------------------------

void EditTool::drawText(TToolPainter &painter, const TPointD &p, double unit,
                        std::string text) {
  painter.save();
  painter.translate(p.x, p.y);
  double sc = unit * 1.6;
  /*
double w = sc * painter.textWidth(text, GLUT_STROKE_ROMAN);
double h = sc;
painter.setColor(0.9,0.9,0.1,0.5);
painter.fillRect(0,0,w,h);
painter.setColor(0,0,0);
*/

  painter.scale(sc, sc);
  painter.drawText(TPointD(8, -3), text);
  painter.restore();
}

//-----------------------------------------------------------------------------

void EditTool::drawMainHandle(TToolPainter &painter) {
  // Initialize local preference variables
  const TPixel32 normalColor = Preferences::instance()->getAnimateToolColor();
  const TPixel32 highlightedColor = TPixel32(150, 255, 140);
  const double prefScale = Preferences::instance()->getAnimateToolHandleSize();
  const bool showText    = prefScale >= MinTextVisibilityScale;

  // collect information
  TXsheet *xsh         = getXsheet();
  TStageObjectId objId = getObjectId();
  int frame            = getFrame();
  TAffine parentAff    = xsh->getParentPlacement(objId, frame);
  TAffine aff          = xsh->getPlacement(objId, frame);
  TPointD center       = Stage::inch * xsh->getCenter(objId, frame);
  double devPixRatio   = m_viewer->getDevPixRatio();
  // the gadget appears on the center of the level. orientation and dimension
  // are independent of the movement of the level
  painter.save();

  painter.concat(parentAff.inv() * TTranslation(aff * center));

  // so in the system of ref. of the gadget the center is always in the origin
  center = TPointD();

  // Keep text at a DPI-aware screen size while the handle scales.
  const double textUnit  = painter.pixelSize() * devPixRatio;
  const double unit      = textUnit * prefScale;
  const double labelUnit = std::max(unit, textUnit);
  bool dragging          = m_dragTool != 0;

  // draw center
  painter.setColor(m_highlightedDevice == Center ? highlightedColor
                                                 : normalColor);
  painter.pushId(Center);
  if (isPicking())
    painter.drawDisk(center, unit * 12);
  else {
    painter.drawCircle(center, unit * 10);
    painter.drawCircle(center, unit * 8);
    if (showText && m_highlightedDevice == Center && !dragging)
      drawText(painter, center + TPointD(4 * labelUnit, 0), textUnit,
               "Move center");
  }
  painter.popId();

  // draw label (column/pegbar name; possibly camera icon)
  painter.setColor(normalColor);
  if (showText && (objId.isColumn() || objId.isPegbar())) {
    painter.save();
    painter.translate(center.x + labelUnit * 10, center.y - labelUnit * 20);
    TStageObject *pegbar = xsh->getStageObject(objId);
    std::string name     = pegbar->getFullName();
    painter.scale(textUnit * 2, textUnit * 1.5);
    painter.drawText(TPointD(0, 0), name);
    painter.restore();
  } else if (objId.isCamera()) {
    painter.save();
    painter.translate(center.x + unit * 10, center.y - unit * 20);
    painter.scale(unit, unit);
    drawCameraIcon(painter);
    painter.restore();
  }

  // draw rotation handle
  const double delta = 30;
  painter.setColor(m_highlightedDevice == Rotation ? highlightedColor
                                                   : normalColor);
  painter.pushId(Rotation);
  TPointD p = center + unit * TPointD(0, delta);
  if (isPicking())
    painter.drawDisk(p, unit * 10);
  else
    painter.drawDisk(p, unit * 5);
  painter.popId();
  if (showText && m_highlightedDevice == Rotation && !dragging && !isPicking())
    drawText(painter, p, textUnit, "Rotate");
  painter.setColor(normalColor);
  painter.drawSegment(p, center);

  // draw scale handle
  p        = center + m_currentScaleFactor * unit * delta * TPointD(-1, -1);
  double r = unit * 3;
  double f = 5;
  TRectD hitRect;

  painter.setColor(m_highlightedDevice == Scale ? highlightedColor
                                                : normalColor);
  painter.pushId(Scale);
  hitRect =
      TRectD(p.x - (f - 2) * r, p.y - (f - 2) * r, p.x + r * 2, p.y + r * 2);
  // painter.drawRect(hitRect);
  if (isPicking())
    painter.fillRect(hitRect);
  else
    painter.drawRect(p.x - r, p.y - r, p.x + r, p.y + r);
  painter.popId();
  TPointD scaleTooltipPos = p + labelUnit * TPointD(-16, -16);
  if (showText && m_highlightedDevice == Scale && !dragging && !isPicking())
    drawText(painter, scaleTooltipPos, textUnit, "Scale");

  painter.setColor(normalColor);
  painter.drawSegment(p, center);

  TPointD q;
  double dd = unit * 10;
  q         = p + TPointD(dd, dd);
  painter.setColor(m_highlightedDevice == ScaleXY ? highlightedColor
                                                  : normalColor);
  painter.pushId(ScaleXY);
  hitRect =
      TRectD(q.x - 2 * r, q.y - 2 * r, q.x + r * (f - 2), q.y + r * (f - 2));
  // painter.drawRect(hitRect);
  if (isPicking())
    painter.fillRect(hitRect);
  else
    painter.drawRect(q.x - r, q.y - r, q.x + r, q.y + r);
  painter.popId();
  if (showText && m_highlightedDevice == ScaleXY && !dragging && !isPicking())
    drawText(painter, scaleTooltipPos, textUnit, "Horizontal/Vertical scale");

  // draw shear handle
  p = center + m_currentScaleFactor * unit * delta * TPointD(1, -1);
  painter.setColor(m_highlightedDevice == Shear ? highlightedColor
                                                : normalColor);
  painter.pushId(Shear);
  if (isPicking()) {
    painter.begin(TToolPainter::Polygon);
    painter.vertex(p.x - unit * 6, p.y - unit * 3);
    painter.vertex(p.x - unit * 3, p.y - unit * 3);
    painter.vertex(p.x + unit * 6, p.y + unit * 3);
    painter.vertex(p.x + unit * 3, p.y + unit * 3);
    painter.vertex(p.x - unit * 6, p.y - unit * 3);
    painter.end();
  } else {
    painter.begin(TToolPainter::LineStrip);
    painter.vertex(p.x - unit * 6, p.y - unit * 3);
    painter.vertex(p.x - unit * 3, p.y - unit * 3);
    painter.vertex(p.x + unit * 6, p.y + unit * 3);
    painter.vertex(p.x + unit * 3, p.y + unit * 3);
    painter.vertex(p.x - unit * 6, p.y - unit * 3);
    painter.end();
  }
  painter.popId();
  if (showText && m_highlightedDevice == Shear && !dragging)
    drawText(painter, p + TPointD(0, -labelUnit * 10), textUnit, "Shear");
  painter.setColor(normalColor);
  painter.drawSegment(p, center);

  if (objId.isCamera()) {
    if (xsh->getStageObjectTree()->getCurrentCameraId() != objId) {
      painter.setColor(normalColor);
      painter.setStipple(0x1111);
      TRectD cameraRect = TTool::getApplication()
                              ->getCurrentScene()
                              ->getScene()
                              ->getCurrentCamera()
                              ->getStageRect();
      painter.drawRect(cameraRect);
      painter.setSolid();
    }
  }
  painter.restore();
}
//-----------------------------------------------------------------------------

void EditTool::draw(TToolPainter &painter) {
  // the tool is using the coordinate system of the parent object
  // painter.setColor(1,0,1);
  // painter.drawCircle(crossHair,50);

  /*-- Show nothing on Level Editing mode --*/
  if (TTool::getApplication()->getCurrentFrame()->isEditingLevel()) return;

  // if the column and its children are all hidden, only draw fx gadgets
  if (!transformEnabled()) {
    m_fxGadgetController->draw(painter, isPicking());
    return;
  }

  // GLOBAL DEFINITION OF COLORS AND SCALE FOR THIS FUNCTION
  const TPixel32 normalColor = Preferences::instance()->getAnimateToolColor();
  const TPixel32 highlightedColor = TPixel32(150, 255, 140);
  const double prefScale = Preferences::instance()->getAnimateToolHandleSize();
  const bool showText    = prefScale >= MinTextVisibilityScale;

  TXsheet *xsh         = getXsheet();
  /*-- Obtain ID of the current editing stage object --*/
  TStageObjectId objId = getObjectId();
  int frame            = getFrame();
  TAffine parentAff    = xsh->getParentPlacement(objId, frame);
  TAffine aff          = xsh->getPlacement(objId, frame);
  TPointD center       = Stage::inch * xsh->getCenter(objId, frame);

  /*-- Enable Z translation on 3D view --*/
  if (getViewer()->is3DView()) {
    painter.save();
    painter.pushId(ZTranslation);
    painter.setColor(m_highlightedDevice == ZTranslation ? highlightedColor
                                                         : normalColor);
    painter.save();
    double z = xsh->getZ(objId, frame);
    painter.translate(TPointD(0, -1) + z * painter.depth());
    // Apply prefScale to the 3D arrow as well
    drawArrow(painter, 50 * prefScale, isPicking());
    painter.popId();
    painter.restore();
    painter.restore();
    return;
  }

  // Edit-all
  if (m_activeAxis.getValue() == L"All") {
    if (!m_fxGadgetController->isEditingNonZeraryFx()) drawMainHandle(painter);
    m_fxGadgetController->draw(painter, isPicking());
    return;
  }

  // Keep text at a DPI-aware screen size while the handle scales.
  const double textUnit  = getPixelSize();
  const double unit      = textUnit * prefScale;
  const double labelUnit = std::max(unit, textUnit);

  /*-- Obtain object's center position --*/
  painter.save();
  painter.concat(parentAff.inv() * TTranslation(aff * TPointD(0.0, 0.0)));
  painter.setColor(normalColor);
  painter.drawDisk(TPointD(0.0, 0.0), unit * 4);
  painter.restore();

  /*-- Z translation : Draw arrow mark (placed at the camera center) --*/
  if (m_activeAxis.getValue() == L"Position" &&
      m_highlightedDevice == ZTranslation) {
    painter.setColor(normalColor);
    painter.save();
    TStageObjectId currentCamId =
        TStageObjectId::CameraId(xsh->getCameraColumnIndex());
    TAffine camParentAff = xsh->getParentPlacement(currentCamId, frame);
    TAffine camAff       = xsh->getPlacement(currentCamId, frame);
    painter.concat(camParentAff.inv() *
                   TTranslation(camAff * TPointD(0.0, 0.0)));
    painter.scale(unit * 8, unit * 8);
    drawZArrow(painter);
    painter.restore();
  } else if (m_activeAxis.getValue() == L"Rotation" ||
             m_activeAxis.getValue() == L"Position") {
    painter.save();
    painter.concat(parentAff.inv() * aff * TTranslation(center));
    painter.scale(unit, unit);
    painter.setColor(normalColor);
    const int crossHairRadius = 100;
    painter.begin(TToolPainter::Lines);
    painter.vertex(-crossHairRadius, 0);
    painter.vertex(crossHairRadius, 0);
    painter.vertex(0, -crossHairRadius);
    painter.vertex(0, crossHairRadius);
    painter.end();
    painter.restore();
  }

  painter.save();
  painter.concat(parentAff.inv() * TTranslation(aff * center));
  center = TPointD();

  // Draw center with highlight
  painter.setColor(m_highlightedDevice == Center ? highlightedColor
                                                 : normalColor);
  painter.pushId(Center);
  {
    painter.drawCircle(center, unit * 10);
    painter.drawCircle(center, unit * 8);
    painter.begin(TToolPainter::Lines);
    painter.vertex(-unit * 8, 0.0);
    painter.vertex(unit * 8, 0.0);
    painter.vertex(0.0, -unit * 8);
    painter.vertex(0.0, unit * 8);
    painter.end();
  }
  painter.popId();

  // draw label (column/pegbar name; possibly camera icon)
  painter.setColor(normalColor);

  /*-- Object name --*/
  TStageObject *pegbar = xsh->getStageObject(objId);
  std::string name     = pegbar->getFullName();
  if (showText && (objId.isColumn() || objId.isPegbar() || objId.isTable())) {
    painter.save();
    painter.translate(center.x + labelUnit * 10, center.y - labelUnit * 20);
    painter.scale(textUnit * 2, textUnit * 1.5);
    painter.drawText(TPointD(0, 0), name);
    painter.restore();
  } else if (objId.isCamera()) {
    if (showText) {
      painter.save();
      painter.translate(center.x + labelUnit * 10, center.y - labelUnit * 20);
      painter.scale(textUnit * 2, textUnit * 1.5);
      painter.drawText(TPointD(12 * labelUnit / textUnit, 0), name);
      painter.restore();
    }
    painter.save();
    painter.translate(center.x + unit * 10, center.y - unit * 20);
    painter.scale(unit, unit);
    drawCameraIcon(painter);
    painter.restore();
  }

  /*--- When editing non-active camera, draw its camera frame ---*/
  if (objId.isCamera()) {
    if (xsh->getStageObjectTree()->getCurrentCameraId() != objId) {
      painter.setColor(normalColor);
      painter.setStipple(0x1111);
      TRectD cameraRect = TTool::getApplication()
                              ->getCurrentScene()
                              ->getScene()
                              ->getCurrentCamera()
                              ->getStageRect();
      painter.drawRect(cameraRect);
      painter.setSolid();
    }
  }
  painter.restore();
  m_fxGadgetController->draw(painter, isPicking());
}

//=============================================================================

void EditTool::onActivate() {
  if (m_firstTime) {
    m_lockCenterX.setValue(LockCenterX ? 1 : 0);
    m_lockCenterY.setValue(LockCenterY ? 1 : 0);
    m_lockPositionX.setValue(LockPositionX ? 1 : 0);
    m_lockPositionY.setValue(LockPositionY ? 1 : 0);
    m_lockRotation.setValue(LockRotation ? 1 : 0);
    m_lockShearH.setValue(LockShearH ? 1 : 0);
    m_lockShearV.setValue(LockShearV ? 1 : 0);
    m_lockScaleH.setValue(LockScaleH ? 1 : 0);
    m_lockScaleV.setValue(LockScaleV ? 1 : 0);
    m_lockGlobalScale.setValue(LockGlobalScale ? 1 : 0);

    m_showEWNSposition.setValue(ShowEWNSposition ? 1 : 0);
    m_showZposition.setValue(ShowZposition ? 1 : 0);
    m_showSOposition.setValue(ShowSOposition ? 1 : 0);
    m_showRotation.setValue(ShowRotation ? 1 : 0);
    m_showGlobalScale.setValue(ShowGlobalScale ? 1 : 0);
    m_showHVscale.setValue(ShowHVscale ? 1 : 0);
    m_showShear.setValue(ShowShear ? 1 : 0);
    m_showCenterPosition.setValue(ShowCenterPosition ? 1 : 0);

    m_fxGadgetController = new FxGadgetController(this);

    /*
m_foo.setTool(this);
m_foo.setFxHandle(getApplication()->getCurrentFx());
*/

    m_firstTime = false;
  }

  TStageObjectId objId = getObjectId();
  if (objId == TStageObjectId::NoneId) {
    int index    = getColumnIndex();
    TXsheet *xsh = TTool::getApplication()->getCurrentXsheet()->getXsheet();
    if (index == -1)
      objId = TStageObjectId::CameraId(xsh->getCameraColumnIndex());
    else
      objId = TStageObjectId::ColumnId(index);
  }
  TTool::getApplication()->getCurrentObject()->setObjectId(objId);
}

//=============================================================================

void EditTool::onDeactivate() {
  if (m_dragTool) {
    m_dragTool->leftButtonUp();
    TUndoManager::manager()->endBlock();
    delete m_dragTool;
    m_dragTool = nullptr;
  }
}

//-----------------------------------------------------------------------------

bool EditTool::onPropertyChanged(std::string propertyName) {
  if (propertyName == m_lockCenterX.getName())
    LockCenterX = (int)m_lockCenterX.getValue();

  else if (propertyName == m_lockCenterY.getName())
    LockCenterY = (int)m_lockCenterY.getValue();

  else if (propertyName == m_lockPositionX.getName())
    LockPositionX = (int)m_lockPositionX.getValue();

  else if (propertyName == m_lockPositionY.getName())
    LockPositionY = (int)m_lockPositionY.getValue();

  else if (propertyName == m_lockRotation.getName())
    LockRotation = (int)m_lockRotation.getValue();

  else if (propertyName == m_lockShearH.getName())
    LockShearH = (int)m_lockShearH.getValue();

  else if (propertyName == m_lockShearV.getName())
    LockShearV = (int)m_lockShearV.getValue();

  else if (propertyName == m_lockScaleH.getName())
    LockScaleH = (int)m_lockScaleH.getValue();

  else if (propertyName == m_lockScaleV.getName())
    LockScaleV = (int)m_lockScaleV.getValue();

  else if (propertyName == m_lockGlobalScale.getName())
    LockGlobalScale = (int)m_lockGlobalScale.getValue();

  else if (propertyName == m_showEWNSposition.getName())
    ShowEWNSposition = (int)m_showEWNSposition.getValue();

  else if (propertyName == m_showZposition.getName())
    ShowZposition = (int)m_showZposition.getValue();

  else if (propertyName == m_showSOposition.getName())
    ShowSOposition = (int)m_showSOposition.getValue();

  else if (propertyName == m_showRotation.getName())
    ShowRotation = (int)m_showRotation.getValue();

  else if (propertyName == m_showGlobalScale.getName())
    ShowGlobalScale = (int)m_showGlobalScale.getValue();

  else if (propertyName == m_showHVscale.getName())
    ShowHVscale = (int)m_showHVscale.getValue();

  else if (propertyName == m_showShear.getName())
    ShowShear = (int)m_showShear.getValue();

  else if (propertyName == m_showCenterPosition.getName())
    ShowCenterPosition = (int)m_showCenterPosition.getValue();

  /*-- Active Axis change --*/
  else if (propertyName == m_activeAxis.getName()) {
    std::wstring activeAxis = m_activeAxis.getValue();
    if (activeAxis == L"Position")
      m_what = Translation;
    else if (activeAxis == L"Rotation")
      m_what = Rotation;
    else if (activeAxis == L"Scale")
      m_what = Scale;
    else if (activeAxis == L"Shear")
      m_what = Shear;
    else if (activeAxis == L"Center")
      m_what = Center;
    else if (activeAxis == L"All")
      m_what = None;
  }

  return true;
}

//-----------------------------------------------------------------------------

int EditTool::getCursorId() const {
  int ret;
  // cursor for controlling the fx gadget
  if (m_highlightedDevice >= 1000)
    ret = ToolCursor::FxGadgetCursor;
  else if (transformEnabled()) {
    // switch cursors depending on the active axis
    std::wstring activeAxis = m_activeAxis.getValue();
    if (activeAxis == L"Position") {
      if (m_highlightedDevice == ZTranslation)
        ret = ToolCursor::MoveZCursor;
      else if (LockPositionX && LockPositionY)
        return ToolCursor::DisableCursor;
      else if (LockPositionX)
        ret = ToolCursor::MoveNSCursor;
      else if (LockPositionY)
        ret = ToolCursor::MoveEWCursor;
      else
        ret = ToolCursor::MoveCursor;
    } else if (activeAxis == L"Rotation") {
      ret = ToolCursor::RotCursor;
    } else if (activeAxis == L"Scale") {
      if (m_highlightedDevice == ScaleXY) {
        if (LockScaleH && LockScaleV)
          return ToolCursor::DisableCursor;
        else if (LockScaleH)
          ret = ToolCursor::ScaleVCursor;
        else if (LockScaleV)
          ret = ToolCursor::ScaleHCursor;
        else
          ret = ToolCursor::ScaleHVCursor;
      } else
        ret = ToolCursor::ScaleGlobalCursor;
    } else if (activeAxis == L"Shear") {
      if (LockShearH && LockShearV)
        return ToolCursor::DisableCursor;
      else if (LockShearH)
        ret = ToolCursor::ScaleVCursor;
      else if (LockShearV)
        ret = ToolCursor::ScaleHCursor;
      else
        ret = ToolCursor::ScaleCursor;
    } else if (activeAxis == L"Center") {
      if (LockCenterX && LockCenterY)
        return ToolCursor::DisableCursor;
      else if (LockCenterX)
        ret = ToolCursor::MoveNSCursor;
      else if (LockCenterY)
        ret = ToolCursor::MoveEWCursor;
      else
        ret = ToolCursor::MoveCursor;
    } else
      ret = ToolCursor::StrokeSelectCursor;
  } else
    return ToolCursor::DisableCursor;
  // precise control with pressing Alt key
  if (m_isAltPressed) ret = ret | ToolCursor::Ex_Precise;
  return ret;
}

//-----------------------------------------------------------------------------
// overriding TTool::updateEnabled()
std::wstring EditTool::updateEnabled(int rowIndex, int columnIndex) {
  // toolType = TTool::ColumnTool
  // targetType = TTool::AllTargets;

  // Disable every tool during playback
  if (m_application->getCurrentFrame()->isPlaying())
    return (enable(false), std::wstring());

  // Disable in Level Strip
  if (m_application->getCurrentFrame()->isEditingLevel())
    return (
        enable(false),
        uiText("QObject",
               QT_TRANSLATE_NOOP(
                   "QObject",
                   "The current tool cannot be used in Level Strip mode.")));

  // if an object other than column is selected, then enable the tool
  // regardless of the current column state
  TStageObjectId objId = m_application->getCurrentObject()->getObjectId();
  if (!objId.isColumn()) return (enable(true), std::wstring());

  // Retrieve vars and view modes
  TXsheet *xsh = m_application->getCurrentXsheet()->getXsheet();
  // if a column object is selected, switch the inspected column to it
  TXshColumn *column = xsh->getColumn(objId.getIndex());

  // disable if the column is empty
  if (!column || column->isEmpty()) return (enable(false), std::wstring());

  if (column->getSoundColumn())
    return (
        enable(false),
        uiText("QObject",
               QT_TRANSLATE_NOOP(
                   "QObject", "It is not possible to edit the audio column.")));

  else if (column->getSoundTextColumn())
    return (
        enable(false),
        uiText(
            "QObject",
            QT_TRANSLATE_NOOP(
                "QObject",
                "Note columns can only be edited in the xsheet or timeline.")));

  // Enable to control Fx gadgets even on the locked or hidden columns
  if (m_fxGadgetController && m_fxGadgetController->hasGadget())
    return (enable(true), std::wstring());

  // Check against unplaced columns
  if (column->isLocked())
    return (enable(false),
            uiText("QObject", QT_TRANSLATE_NOOP(
                                  "QObject", "The current column is locked.")));

  // check if the current column and all of its child columns are hidden
  if (!hasVisibleChildColumn(xsh->getStageObject(objId), xsh))
    return (enable(false),
            uiText("QObject", QT_TRANSLATE_NOOP(
                                  "QObject", "The current column is hidden.")));

  return (enable(true), std::wstring());
}

//=============================================================================

EditTool arrowTool;
