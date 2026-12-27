#pragma once

#ifndef STAGEVISITOR_H
#define STAGEVISITOR_H

// TnzCore includes
#include "timage.h"
#include "trastercm.h"
#include "trasterimage.h"
#include "tpalette.h"
#include "tvectorimage.h"
#include "canvas/tcanvastypes.h"
#include <functional>
#include <map>
#include <string>
#include <vector>

// TnzExt includes
#include "ext/plasticvisualsettings.h"

// TnzLib includes
#include "toonz/imagepainter.h"
#include "stageplayer.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=============================================================================

//    Forward declarations

class ToonzScene;
class TXsheet;
class TXshSimpleLevel;
class TXshLevel;
class TFrameId;
class OnionSkinMask;
class TFx;
class TXshColumn;
class TVectorImage;
class TRasterImage;
class TToonzImage;
class TMeshImage;
class TStroke;
class TStageObject;
class TVectorRenderData;
struct PlasticVisualSettings;

namespace Stage {
class Player;
}

//=============================================================================

class TCanvas;
namespace Viewer3D {
struct Look;
}

namespace Stage {

DVVAR extern const double inch;

//**********************************************************************************************
//    Visitor  declaration
//**********************************************************************************************

//! Stage::Visitor is the abstract class model related to <I> scene visiting
//! <\I>.
/*!
  Iterating a scene to perform some task on its content is a typical task in
Toonz.
  Scene visiting is here intended as an implementation of the <I>
visitor-visitable <\I>
  pattern applied to Toonz scenes, where the \a visitable objects are of type
Stage::Player,
  and visitors are reimplemented from the Stage::Visitor class.
\n\n
  The Stage::Player class is the rough equivalent of a level at a specific scene
frame (the term
  \a Player being more legacy rather than having a definite sense I guess),
which in particular
  can be seen as an \a image occurring in scene compositing. Stage::Player
actually have a lot
  more insights about onion skinning, image placement, and other stuff - be sure
to check it
  thorough.
\n\n
  When visiting a scene, the Players are supplied to Stage::Visitor instances
sorted in compositing
  order - so e.g. the first Player is intended \a below the last one.

\sa The Stage::Player class and the global visit() functions.
*/

class DVAPI Visitor {
public:
  //! Generic painting visual options (a copy: callers pass temporaries)
  const ImagePainter::VisualSettings m_vs;

public:
  Visitor(const ImagePainter::VisualSettings &vs) : m_vs(vs) {}
  virtual ~Visitor() {}

  virtual void onImage(
      const Player &player) = 0;  //!< The \a visitation function.

  virtual void onRasterImage(TRasterImage *ri, const Stage::Player &data) = 0;

  // I've not checked the actual meaning of the methods below. They are unused
  // in Toonz, but *are*
  // used in Toonz derivative works such as Tab or LineTest. They deal with
  // OpenGL stencil buffer.

  virtual void enableMask()  = 0;
  virtual void disableMask() = 0;

  virtual void beginMask() = 0;
  virtual void endMask()   = 0;
};

//**********************************************************************************************
//    Visitation  functions
//**********************************************************************************************

// This class (sadly?) disappears from Stage::Visitor's visibility - it's just a
// visit() option.

struct DVAPI VisitArgs {
  ToonzScene *m_scene;
  TXsheet *m_xsh;
  int m_row;
  int m_col;

  const OnionSkinMask *m_osm;
  int m_xsheetLevel;
  TFrameId m_currentFrameId;
  bool m_camera3d;
  bool m_isPlaying;
  bool m_onlyVisible;
  bool m_checkPreviewVisibility;
  bool m_rasterizePli;
  int m_isGuidedDrawingEnabled;
  int m_guidedFrontStroke;
  int m_guidedBackStroke;
#if defined(x64)
  TRasterImageP m_liveViewImage = 0;
  TRasterImageP m_lineupImage   = 0;
  Stage::Player m_liveViewPlayer;
  Stage::Player m_lineupPlayer;
#endif

public:
  VisitArgs()
      : m_scene(0)
      , m_xsh(0)
      , m_row(0)
      , m_col(0)
      , m_osm(0)
      , m_xsheetLevel(0)
      , m_camera3d(false)
      , m_isPlaying(false)
      , m_onlyVisible(false)
      , m_checkPreviewVisibility(false)
      , m_isGuidedDrawingEnabled(0)
      , m_guidedFrontStroke(-1)
      , m_guidedBackStroke(-1)
      , m_rasterizePli(false) {}
};

//=============================================================================

DVAPI void visit(Visitor &visitor, const VisitArgs &args);

//-----------------------------------------------------------------------------

DVAPI void visit(Visitor &visitor, ToonzScene *scene, TXsheet *xsh, int row);

//-----------------------------------------------------------------------------

DVAPI void visit(Visitor &visitor, TXshSimpleLevel *level, const TFrameId &fid,
                 const OnionSkinMask &osm, bool isPlaying);

//-----------------------------------------------------------------------------

DVAPI void visit(Visitor &visitor, TXshLevel *level, const TFrameId &fid,
                 const OnionSkinMask &osm, bool isPlaying);

//! The stage object of \p player to be Plastic-deformed, or 0 if the rules
//! do not deform it (a column under a mesh column, the mesh level there,
//! the deformation shown).
DVAPI TStageObject *plasticDeformedObject(const Player &player,
                                          const PlasticVisualSettings &pvs);

//! Where the image of \p player is, in its plane of the scene. False for a
//! mesh, or nothing.
DVAPI bool layerBBox(const Player &player, TRectD &bbox);

//**********************************************************************************************
//    RasterPainter's OpenGL
//**********************************************************************************************

/*!
  What RasterPainter draws with OpenGL, on the current context, when it has
  no raster to draw on (step 17.1d of doc/nexttoonz_core_noqt.md, decision
  Q17.1-B): the interface's OpenGL library (toonzglview) installs it at
  start-up (ToonzGlView::install()). Without it a RasterPainter can draw
  only on a raster set with setTarget(); without either it draws nothing
  and hasTargetFailed() says so.
*/
class DVAPI RasterPainterGl {
public:
  virtual ~RasterPainterGl() {}

  //! The stencil masks (TStencilControl).
  virtual void beginMask() const   = 0;
  virtual void endMask() const     = 0;
  virtual void enableMask() const  = 0;
  virtual void disableMask() const = 0;

  //! \p ras (premultiplied) blended over the context, its bottom left
  //! corner at \p pos, in the context's pixels.
  virtual void drawPixels(const TRaster32P &ras, const TPoint &pos) const = 0;
  //! The grey outline of a raster of \p size placed by \p aff (the
  //! bounding box option).
  virtual void drawBBox(const TAffine &aff, const TDimension &size) const = 0;

  //! Writes only the channels of \p colorMask (TRop::RChan, ...); 0: all.
  virtual void setColorMask(int colorMask) const = 0;
  //! A vector image, as a stencil mask when \p asMask; the guided
  //! drawing's stroke, if any, in \p guidedStroke.
  virtual void drawVectorImage(const TVectorRenderData &rd, TVectorImage *vi,
                               bool asMask,
                               TStroke **guidedStroke) const = 0;

  //! A mesh image's wireframe, stacking order and rigidity, as the visual
  //! settings say.
  virtual void drawMeshImage(TMeshImage *mi, const Player &player,
                             const ImagePainter::VisualSettings &vs,
                             const TAffine &viewAff) const = 0;
  //! \p player's image, textured on its Plastic-deformed mesh.
  virtual void drawPlasticDeformedImage(TStageObject *obj,
                                        const Player &player,
                                        const ImagePainter::VisualSettings &vs,
                                        const TAffine &viewAff) const = 0;
  //! Whether the calling thread may draw a Plastic deformation: on the
  //! interface's thread only, as before (decision Q17.1-F).
  virtual bool canDrawPlasticHere() const = 0;
};

struct FrameParts;  // toonz/stageparts.h
struct FrameRange;
class FrozenFrame;
class RasterCopies;

//! Sets it, returning the one it replaces (nullptr: none).
DVAPI const RasterPainterGl *setRasterPainterGl(const RasterPainterGl *gl);
DVAPI const RasterPainterGl *rasterPainterGl();

//**********************************************************************************************
//    FrameRecord  declaration
//**********************************************************************************************

//! What a RasterPainter would draw of a frame, kept to be drawn later by
//! another thread (RasterPainter::setRecord() and replay()): nothing in it
//! belongs to the scene. See FrozenFrame (toonz/framesnapshot.h), which is
//! what to use.
class DVAPI FrameRecord {
public:
  struct Item {
    enum Kind {
      VectorImage,
      Raster,
      BeginMask,
      EndMask,
      EnableMask,
      DisableMask
    } m_kind;

    TVectorImageP m_image;  //!< A copy, with a palette of its own.
    Player m_player;        //!< Without its level and its xsheet.

    TRaster32P m_raster;  //!< Raster images already put together.
    TPoint m_pos;         //!< Where its bottom left corner goes.
  };

private:
  std::vector<Item> m_items;
  //! The copies made, while recording.
  std::map<const TVectorImage *, TVectorImageP> m_imageCopies;
  std::map<TPalette *, TPaletteP> m_paletteCopies;

public:
  const std::vector<Item> &items() const { return m_items; }

  void addVectorImage(const TVectorImage *vi, const Player &player);
  void addRaster(const TRaster32P &ras, const TPoint &pos);
  void addMask(Item::Kind kind);
  void finish();
};

//**********************************************************************************************
//    Specific Visitor  declarations
//**********************************************************************************************

//! Stage::RasterPainter is the object responsible for drawing scene contents on
//! a standard
//! Toonz SceneViewer panel.
/*!
  This class performs standard <I> camera-stand <\I> scene renderization.
  It renders every supported Toonz image type (including Plastic's texturized
  mesh-based
  image deformation), deals with onion-skin, and other stuff.

  \warning The RasterPainter visitor expects an active OpenGL context, unless
  it has been given a raster to draw on with setTarget().
*/

class DVAPI RasterPainter final : public Visitor {
private:
  //! Class used to deal with composition of raster images. A Node instance
  //! represents a
  //! raster image to be flushed on VRAM. Observe that at the moment raster
  //! composition
  //! is on the RAM side - the composed product is then flushed entirely.
  struct Node {
    // NOTE: This class should be considered obsolete. In theory, each onImage()
    // should be
    // able to write on top of the composition on its own.

    enum OnionMode { eOnionSkinNone, eOnionSkinFront, eOnionSkinBack };

    TRasterP m_raster;    //!< The raster to be rendered
    TPalette *m_palette;  //!< Its palette for colormap rasters
    TAffine m_aff;        //!< Affine which must transform the raster
    TRectD m_bbox;        //!< The clipping rect (on output)
    TRect m_savebox;      //!< The clipping rect (on input)
    int m_alpha;          //!< The node's transparency (I guess up to 255)
    OnionMode m_onionMode;
    int m_frame;
    bool m_isCurrentColumn;
    bool m_isFirstColumn;
    bool m_doPremultiply;  //!< Whether the image must be premultiplied
    bool m_whiteTransp;    //!< Whether white must be intended as transparent

    TPixel32 m_filterColor;
    int m_part = -1;  //!< See RasterPainter::setRange()
    //! m_aff without its translations: the view's, then the picture's own.
    TAffine m_placed;
    TPointD m_shift;
    int m_column = -1;  //!< The one of the xsheet that is looked at.

  public:
    Node(const TRasterP &raster, TPalette *palette, int alpha,
         const TAffine &aff, const TRect &savebox, const TRectD &bbox,
         int frame, bool isCurrentColumn, OnionMode onionMode,
         bool doPremultiply, bool whiteTransp, bool isFirstColumn,
         TPixel32 filterColor = TPixel32::Black)
        : m_raster(raster)
        , m_aff(aff)
        , m_savebox(savebox)
        , m_bbox(bbox)
        , m_palette(palette)
        , m_alpha(alpha)
        , m_frame(frame)
        , m_isCurrentColumn(isCurrentColumn)
        , m_onionMode(onionMode)
        , m_doPremultiply(doPremultiply)
        , m_whiteTransp(whiteTransp)
        , m_isFirstColumn(isFirstColumn)
        , m_filterColor(filterColor) {}
  };

  struct VisualizationOptions {
    bool m_singleColumnEnabled;  //!< Whether only current column should be
                                 //! rendered
    bool m_checkFlags;           //   ... o.o? ....
  };

private:
  TDimension m_dim;   //!< Size of the associated OpenGL context to render on
  TRect m_clipRect;   //!< Clipping rect on the OpenGL context
  TAffine m_viewAff;  //!< Affine each image must be transformed through
  std::vector<Node> m_nodes;  //!< Stack of raster images to be flushed to VRAM
  int m_maskLevel;
  bool m_singleColumnEnabled;
  bool m_checkFlags;
  std::string m_currentImageId; // Used to update the autoClose cache

  // darken blended view mode for viewing the non-cleanuped and stacked drawings
  bool m_doRasterDarkenBlendedView;

  std::vector<TStroke *> m_guidedStrokes;

  TRaster32P m_target;  //!< Drawn on, on the CPU, instead of OpenGL (if set)
  bool m_targetFailed;  //!< Something could not be drawn on m_target
  bool m_drawWhatItCan = false;  //!< See setDrawWhatItCan()
  int m_hiddenMaskLevel = 0;  //!< Masks drawn without a stencil: not shown
  int m_missing        = 0;      //!< See missing()
  FrameRecord *m_record = nullptr;  //!< See setRecord()
  const Viewer3D::Look *m_look = nullptr;  //!< See setLook()
  FrameParts *m_parts          = nullptr;  //!< See setParts()
  FrameRange *m_range          = nullptr;  //!< See setRange()
  FrozenFrame *m_frozen        = nullptr;  //!< See setFrozen()
  RasterCopies *m_textures     = nullptr;  //!< See setTextures()
  int m_textureSet             = 0;
  TPointD m_origin;                        //!< See setOrigin()
  TCanvasIRect m_area;                     //!< See setArea()
  int m_partCount              = 0;        //!< The parts that came so far

  //! Another part has come: false if it is not to be drawn.
  bool nextPart();
  //! Puts the raster images on \p ras, whose bottom left corner is at
  //! \p pos: all of it, or \p only. The last of the current column.
  int stackNodes(const TRaster32P &ras, const TPoint &pos, const TRect *only);
  void flushRange();
  void freezeNodes();
  void noteNode(const Node &node, const TImage *image,
                const Stage::Player &player);

  //! Something cannot be drawn on m_target (or anywhere): false when the
  //! painter is to give up, true when it goes on without it.
  bool cannotDraw(int what);  // a WithoutOpenGl::What

  //! Blends \p ras (premultiplied) on what is drawn on, at \p pos.
  bool putRaster(const TRaster32P &ras, const TPoint &pos);
  //! Calls \p draw with a canvas on m_target, in the coordinates the view's
  //! affine goes to. False, without calling it, if there is none.
  bool onTarget(const std::function<void(TCanvas &)> &draw);

public:
  RasterPainter(const TDimension &dim, const TAffine &viewAff,
                const TRect &rect, const ImagePainter::VisualSettings &vs,
                bool checkFlags);

  void onImage(const Stage::Player &data) override;
  void onVectorImage(TVectorImage *vi, const Stage::Player &data);
  void onRasterImage(TRasterImage *ri, const Stage::Player &data) override;
  void onToonzImage(TToonzImage *ri, const Stage::Player &data);

  void beginMask() override;
  void endMask() override;
  void enableMask() override;
  void disableMask() override;

  int getNodesCount();
  void clearNodes();


  void flushRasterImages();

  void enableSingleColumn(bool on) { m_singleColumnEnabled = on; }
  bool isSingleColumnEnabled() const { return m_singleColumnEnabled; }

  void setRasterDarkenBlendedView(bool on) { m_doRasterDarkenBlendedView = on; }
  void setCurrentImageId(std::string id) { m_currentImageId = id; }
  std::vector<TStroke *> &getGuidedStrokes() { return m_guidedStrokes; }

  //! Draws on \p target, a raster of the painter's size, on the CPU and with
  //! no OpenGL context: what would be drawn on a context whose origin is the
  //! raster's bottom left corner, translated to its centre (as
  //! ToonzScene::renderFrame() sets one up). Premultiplied, over what is
  //! there. Vector images are drawn with TVectorRasterizer.
  /*!
    Only what a camera-stand render of a frame needs is drawn this way. When
    anything else turns up (a vector style that cannot be drawn on a canvas,
    a Plastic deformation, meshes, masks, a colour mask, guided drawing) the
    painter stops drawing and hasTargetFailed() says so: the caller then
    starts again with OpenGL.
  */
  void setTarget(const TRaster32P &target) { m_target = target; }
  //! Where the view's (0, 0) is on the target, if not in its middle.
  void setOrigin(const TPointD &origin) { m_origin = origin; }
  bool hasTargetFailed() const { return m_targetFailed; }

  //! With a target only: the scene in the 3D view, each layer in its plane
  //! as \p look has it (instead of the painter's affine), with its shadows.
  //! To be visited with VisitArgs::m_camera3d. \p look is not copied.
  void setLook(const Viewer3D::Look *look) { m_look = look; }

  //! What could not be drawn on the raster (decision Q17.1-C): normally the
  //! painter stops at the first such thing (the caller then starts again
  //! with OpenGL); with setDrawWhatItCan(true) it leaves that out, goes on,
  //! and notes why in missing() (a set of WithoutOpenGl::What,
  //! toonz/withoutopengl.h).
  void setDrawWhatItCan(bool on) { m_drawWhatItCan = on; }
  int missing() const { return m_missing; }

  //! With a target of its size, which is left alone: draws nothing, and
  //! notes in \p parts what the frame is made of.
  void setParts(FrameParts *parts) { m_parts = parts; }
  //! With setParts() or setFrozen(): which pixels, if not the target's.
  void setArea(const TCanvasIRect &area) { m_area = area; }
  //! Draws nothing, and puts into \p frame all it takes to draw it later
  //! (toonz/frozenframe.h). With no checks and no colour mask.
  void setFrozen(FrozenFrame *frame) {
    m_frozen = frame;
    m_origin = TPointD();  // which goes in when a tile is drawn
  }
  //! Where the pictures of deformed columns are kept from one time to the
  //! next: the same for setParts() and setFrozen().
  //! \p set: 0, or another number for pictures of another scale, that are
  //! kept beside the first ones.
  void setTextures(RasterCopies *textures, int set = 0) {
    m_textures   = textures;
    m_textureSet = set;
  }
  //! With a target only, and no colour mask: draws no more than \p range
  //! says, which it goes on from and leaves off at.
  void setRange(FrameRange *range) { m_range = range; }
  //! What flushRasterImages() does except putting the rasters on the target:
  //! they stay on the range's group, for another painter to go on from.
  void keepRasterImages();

  //! Draws nothing, and notes in \p record what it would draw; replay()
  //! then draws it, in a painter with the same size, affine and settings and
  //! with no checks. For the settings of ToonzScene::renderFrame() only: no
  //! meshes, no Plastic deformations, no onion skin.
  void setRecord(FrameRecord *record) { m_record = record; }
  void replay(const FrameRecord &record);
};

//=============================================================================

class DVAPI Picker final : public Visitor {
  std::vector<int> m_columnIndexes, m_rows;
  TPointD m_point;
  TAffine m_viewAff;
  double m_minDist2;
  double m_devPixRatio;

  int m_currentColumnIndex = -1;

public:
  Picker(const TAffine &viewAff, const TPointD &p,
         const ImagePainter::VisualSettings &vs, double devPixRatio = 1.0);

  // minimum distance to pick thin vector strokes.
  void setMinimumDistance(double d);

  void onImage(const Stage::Player &data) override;
  void onRasterImage(TRasterImage *ri, const Stage::Player &data) override{};
  void beginMask() override;
  void endMask() override;
  void enableMask() override;
  void disableMask() override;

  int getColumnIndex() const;
  void getColumnIndexes(std::vector<int> &indexes) const;
  int getRow() const;

  void setCurrentColumnIndex(int index) { m_currentColumnIndex = index; }
};

}  // namespace Stage

#endif  // STAGEVISITOR_H
