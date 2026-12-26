#pragma once

#ifndef RULERVIEW_H
#define RULERVIEW_H

//! What shows the numbers of the ruler tool: its option bar.
class RulerView {
public:
  virtual ~RulerView() {}
  virtual void updateValues(bool isRasterLevelEditing, double X, double Y,
                            double W, double H, double A, double L,
                            int Xpix = 0, int Ypix = 0, int Wpix = 0,
                            int Hpix = 0) = 0;
  virtual void resetValues()              = 0;
};

#endif
