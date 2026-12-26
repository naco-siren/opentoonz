#pragma once

#ifndef VIEWERDRAW_INCLUDED
#define VIEWERDRAW_INCLUDED

//
// funzioni per il disegno (OpenGL) di oggetti
// che si vedono nel viewer
//

#include <vector>
#include "tgeometry.h"

// forward declaration
class SceneViewer;
class Ruler;
class TAffine;
class QColor;
class QStringList;
class TCanvas;
namespace Viewer3D {
struct Look;
}
namespace ViewerOverlay {
struct SafeArea;
}

//=============================================================================
// ViewerDraw
//-----------------------------------------------------------------------------

namespace ViewerDraw {

enum {  // cfr drawCamera()
  CAMERA_REFERENCE = 0X1,
  CAMERA_3D        = 0X2,
  SUBCAMERA        = 0X10
};

TRectD getCameraRect();

void drawCameraMask(SceneViewer *viewer);
void drawGuides(SceneViewer *viewer, double viewerScale, Ruler *vRuler,
                Ruler *hRuler);

//! With the modelview matrix of the flat view, in pixels from the centre.
void draw3DCamera(unsigned long flags, double zmin, const Viewer3D::Look &look);
void drawCamera(unsigned long flags, double pixelSize);

void draw3DFrame(double zmin, double phi);
void drawDisk(const QColor &tableColor);
void drawFieldGuide();
void drawColorcard(UCHAR channel);

//! The safe areas that are chosen in the viewer's menu.
std::vector<ViewerOverlay::SafeArea> getSafeAreas();
void drawSafeArea();
void drawCameraGuide(const TRectD &rect);

//! Behind the image of a level that is edited on its own.
void drawLevelBox(const TRectD &box);
void drawPreviewPending(const TRectD &cameraRect);
//! The current object's, if it moves along one. \p pixelSize decides how
//! finely the curve is cut.
void drawMotionPath(const TAffine &viewMatrix, double pixelSize,
                    double devPixRatio);
void drawLocatorCross();
void drawStatus(const TPointD &topLeft, double scale, const QStringList &lines);

//! Clips \p canvas, and what else is drawn while the clip lasts, to
//! \p pixels of the viewer. If that is empty there is no clip.
void clipToPixels(TCanvas &canvas, const TRect &pixels);

}  // namespace

#endif
