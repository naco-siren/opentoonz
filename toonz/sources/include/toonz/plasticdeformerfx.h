#pragma once

#ifndef PLASTICDEFORMERFX_H
#define PLASTICDEFORMERFX_H

// TnzLib includes
#include "toonz/txshsimplelevel.h"
#include "toonz/tstageobject.h"

// TnzBase includes
#include "trasterfx.h"

#include <atomic>

//=====================================================

//    Forward declarations

class TXsheet;
class TMeshImage;
struct PlasticDeformerDataGroup;

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//! PlasticDeformerFx's OpenGL, when the CPU cannot draw the deformed image
//! (step 17.1d of doc/nexttoonz_core_noqt.md, decision Q17.1-B): \p mi
//! textured with \p inTile (its pixels in \p bbox), deformed by
//! \p dataGroup, drawn into \p tile through \p meshToTileAff. False when
//! OpenGL failed (the tile cleared). The interface's OpenGL library
//! (toonzglview) sets it at start-up; without it the tile stays clear and
//! a warning says so (toonz/withoutopengl.h).
typedef bool (*PlasticDeformerGlFallback)(
    TTile &tile, const TTile &inTile, const TRectD &bbox, const TMeshImage &mi,
    const PlasticDeformerDataGroup &dataGroup, const TAffine &meshToTextureAff,
    const TAffine &meshToTileAff, const TRenderSettings &info, bool was64bit);
//! Sets it, returning the one it replaces.
DVAPI PlasticDeformerGlFallback
setPlasticDeformerGlFallback(PlasticDeformerGlFallback fallback);

//=====================================================

//***************************************************************************************************
//    PlasticDeformerFx  declaration
//***************************************************************************************************

//! PlasticDeformerFx is a hidden fx used to inject data about a plastic
//! deformation just above a
//! TLevelColumnFx instance.
class PlasticDeformerFx final : public TRasterFx {
  FX_DECLARATION(PlasticDeformerFx)

  bool m_was64bit = false;

public:
  TXsheet *m_xsh;          //!< The Fx's enclosing Xsheet
  int m_col;               //!< The input column index
  TAffine m_texPlacement;  //!< Texture to mesh reference transform

  TRasterFxPort m_port;  //!< Input port

public:
  PlasticDeformerFx();

  TFx *clone(bool recursive = true) const override;

  bool canHandle(const TRenderSettings &info, double frame) override;

  std::string getAlias(double frame,
                       const TRenderSettings &info) const override;
  bool doGetBBox(double frame, TRectD &bbox,
                 const TRenderSettings &info) override;

  void doCompute(TTile &tile, double frame,
                 const TRenderSettings &info) override;
  void doDryCompute(TRectD &rect, double frame,
                    const TRenderSettings &info) override;

  std::string getPluginId() const override { return std::string(); }

  //! (setPlasticDeformerGlFallback())
  static std::atomic<PlasticDeformerGlFallback> &glFallback();

private:
  void buildRenderSettings(double, TRenderSettings &);

  bool buildTextureData(double, TRenderSettings &, TAffine &);
  bool buildTextureDataSl(double, TRenderSettings &, TAffine &);

  // not implemented
  PlasticDeformerFx(const PlasticDeformerFx &);
  PlasticDeformerFx &operator=(const PlasticDeformerFx &);
};

#endif  // PLASTICDEFORMERFX_H
