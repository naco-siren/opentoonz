#include "toonz/viewer/stagemesh.h"

#include "tcanvasutil.h"
#include "tmeshimage.h"
#include "tpalette.h"
#include "traster.h"
#include "trasterimage.h"
#include "trop.h"
#include "tropcm.h"
#include "ttoonzimage.h"
#include "tvectorimage.h"
#include "tvectorcanvas.h"
#include "tvectorrasterizer.h"
#include "tvectorrenderdata.h"

#include "ext/plasticdeformerstorage.h"
#include "ext/plasticskeletondeformation.h"
#include "ext/plasticvisualsettings.h"

#include "toonz/frozenframe.h"
#include "toonz/onionskinmask.h"
#include "toonz/preferences.h"
#include "toonz/stage.h"
#include "toonz/stagevisitor.h"
#include "toonz/toonzscene.h"
#include "toonz/tstageobject.h"
#include "toonz/tstageobjecttree.h"
#include "toonz/txshcell.h"
#include "toonz/txshchildlevel.h"
#include "toonz/txsheet.h"
#include "toonz/txshleveltypes.h"
#include "toonz/txshsimplelevel.h"

#include <algorithm>
#include <cmath>
#include <functional>

namespace {

// The largest side of a texture drawn for a deformed image.
const int kMaxTexture = 4096;

//-----------------------------------------------------------------------------
// Meshes

// Where vertex \p v of a mesh is: moved by the deformation, if there is one.
TCanvasPoint vertexAt(const TTextureMesh &mesh,
                      const PlasticDeformerDataGroup *group, int m, int v) {
  if (!group) return toCanvas(mesh.vertex(v).P());
  const double *moved = group->m_datas[m].m_output.get() + 2 * v;
  return TCanvasPoint(moved[0], moved[1]);
}

// Calls \p draw with each face, those in front later: (face, mesh).
void forEachFace(const TMeshImage &image, const PlasticDeformerDataGroup *group,
                 const std::function<void(int, int)> &draw) {
  if (group) {
    for (const std::pair<int, int> &face : group->m_sortedFaces)
      draw(face.first, face.second);
    return;
  }
  for (int m = 0; m != (int)image.meshes().size(); ++m) {
    const auto &faces = image.meshes()[m]->faces();
    for (auto f = faces.begin(); f != faces.end(); ++f) draw(f.index(), m);
  }
}

// The faces, each corner in the colour \p color says: (face, vertex, mesh).
void drawFaces(TCanvas &canvas, const TMeshImage &image,
               const PlasticDeformerDataGroup *group,
               const std::function<TCanvasColor(int, int, int)> &color) {
  TCanvasMesh mesh;
  mesh.mode        = TCanvasMesh::Mode::Triangles;
  mesh.smoothEdges = false;
  forEachFace(image, group, [&](int f, int m) {
    const TTextureMesh &from = *image.meshes()[m];
    int v[3];
    from.faceVertices(f, v[0], v[1], v[2]);
    for (int i : v) {
      mesh.positions.push_back(vertexAt(from, group, m, i));
      mesh.colors.push_back(color(f, i, m));
    }
  });
  if (!mesh.isValid()) return;
  TCanvasPaint paint(TCanvasColor(1.f, 1.f, 1.f, 1.f));
  paint.antialias = false;
  canvas.drawMesh(mesh, paint);
}

// A value between two, as a colour between two.
class Ramp {
  double m_min, m_max;
  double m_from[4], m_to[4];

public:
  Ramp(double min, double max, const double from[4], const double to[4])
      : m_min(min), m_max(max) {
    std::copy(from, from + 4, m_from);
    std::copy(to, to + 4, m_to);
  }
  TCanvasColor operator()(double value) const {
    const double range = m_max - m_min;
    double t = 0.5, u = 0.5;
    if (range >= 1e-4)
      t = (value - m_min) / range, u = (m_max - value) / range;
    float c[4];
    for (int i = 0; i < 4; ++i) c[i] = (float)(u * m_from[i] + t * m_to[i]);
    return TCanvasColor(c[0], c[1], c[2], c[3]);
  }
};

void drawEdges(TCanvas &canvas, const TMeshImage &image,
               const PlasticDeformerDataGroup *group,
               const TCanvasColor &color) {
  TCanvasPath path;
  for (int m = 0; m != (int)image.meshes().size(); ++m) {
    const TTextureMesh &mesh = *image.meshes()[m];
    const auto &edges        = mesh.edges();
    for (auto e = edges.begin(); e != edges.end(); ++e)
      path.moveTo(vertexAt(mesh, group, m, e->vertex(0)))
          .lineTo(vertexAt(mesh, group, m, e->vertex(1)));
  }
  if (!path.isEmpty())
    canvas.strokePath(path, TCanvasPen(), TCanvasPaint(color));
}

//-----------------------------------------------------------------------------
// Textures

struct Texture {
  TDimension size;  // empty: there is nothing to draw
  TAffine toImage;  // from its pixels to the image's coordinates
  // Another number when the pixels are to be others; 0: not known
  std::uint64_t content = 0;
  // Draws it, premultiplied, on a raster of that size that is clear
  std::function<void(const TRaster32P &)> paint;
};

template <typename T>
std::uint64_t hashOf(const T &value, std::uint64_t h = 0) {
  return canvasHash(&value, sizeof value, h);
}

// The pixels of a raster and what kind they are.
std::uint64_t hashOf(const TRasterP &ras) {
  const int about[] = {ras->getLx(), ras->getLy(), ras->getPixelSize()};
  std::uint64_t h   = hashOf(about);
  ras->lock();
  for (int y = 0; y < ras->getLy(); ++y)
    h = canvasHash(ras->getRawData(0, y),
                   std::size_t(ras->getLx()) * ras->getPixelSize(), h);
  ras->unlock();
  return h;
}

// For as long as it is there, a palette is in one of its frames.
class PaletteAt {
  TPalette *m_palette;
  int m_oldFrame;

public:
  PaletteAt(TPalette *palette, int frame)
      : m_palette(palette), m_oldFrame(palette->getFrame()) {
    palette->setFrame(frame);
  }
  ~PaletteAt() { m_palette->setFrame(m_oldFrame); }
};

// The scale at which something as large as \p box is drawn on a raster, for
// a view \p scale large.
double textureScale(const TRectD &box, double scale) {
  return std::min({scale, kMaxTexture / std::max(1.0, box.getLx()),
                   kMaxTexture / std::max(1.0, box.getLy())});
}

// One over \p box, and the affine from the image to its pixels.
Texture overBox(const TRectD &box, double scale, TAffine &toPixels) {
  Texture texture;
  texture.size    = TDimension(std::max(1, tceil(box.getLx() * scale)),
                               std::max(1, tceil(box.getLy() * scale)));
  toPixels        = TScale(scale) * TTranslation(-box.getP00());
  texture.toImage = toPixels.inv();
  return texture;
}

// The picture of \p player's cell. \p scale: pixels of the view to a unit of
// the image, for what has no pixels of its own.
Texture textureOf(const Stage::Player &player, double scale) {
  Texture texture;
  if (!player.m_sl) {
    // a sub-xsheet, as its camera's plane has it
    const TXshCell &cell =
        player.m_xsh->getCell(player.m_frame, player.m_column);
    TXshChildLevel *child = cell.getChildLevel();
    if (!child) return texture;
    TXsheet *xsh    = child->getXsheet();
    const int frame = cell.getFrameId().getNumber() - 1;
    const TAffine toCamera =
        xsh->getPlacement(xsh->getStageObjectTree()->getCurrentCameraId(),
                          frame)
            .inv();
    const TRectD box = (toCamera * xsh->getBBox(frame)).enlarge(1.0);
    if (box.isEmpty()) return texture;
    TAffine toPixels;
    texture = overBox(box, textureScale(box, scale), toPixels);
    texture.paint = [=](const TRaster32P &ras) {
      ImagePainter::VisualSettings vs;
      vs.m_plasticVisualSettings.m_drawMeshesWireframe = false;
      ToonzScene::drawFrame(
          ras, TTranslation(-ras->getCenterD()) * toPixels * toCamera, vs,
          false, [&](Stage::RasterPainter &painter) {
            Stage::visit(painter, xsh->getScene(), xsh, frame);
          });
    };
    return texture;
  }

  const TImageP image = player.m_sl->getFrame(player.m_fid, false);
  if (const TVectorImageP vi = image) {
    const TRectD box = vi->getBBox().enlarge(1.0 / std::max(scale, 1e-6));
    if (vi->getStrokeCount() == 0 || box.isEmpty()) return texture;
    TAffine toPixels;
    texture = overBox(box, textureScale(box, scale), toPixels);
    const int frame     = player.m_frame;
    const auto settings = [=] {
      return TVectorRenderData(TVectorRenderData::ProductionSettings(),
                               toPixels, TRect(), vi->getPalette());
    };
    const PaletteAt at(vi->getPalette(), frame);
    const TVectorRenderData rd = settings();
    // (what cannot be drawn on a canvas leaves it empty)
    if (tcanvasCanDraw(rd, vi.getPointer())) {
      TCanvasTrace trace(toCanvas(TRect(texture.size)));
      tcanvasDraw(trace, rd, vi.getPointer());
      texture.content = hashOf(texture.size.lx, hashOf(texture.size.ly));
      for (const TCanvasTrace::Call &call : trace.takeCalls())
        texture.content = hashOf(call.what, texture.content);
    }
    texture.paint = [=](const TRaster32P &ras) {
      const PaletteAt at(vi->getPalette(), frame);
      TVectorRasterizer::draw(ras, vi.getPointer(), settings());
    };
    return texture;
  }

  int subsampling = 1;
  TPoint offset;
  if (const TRasterImageP ri = image) {
    const TRasterP from = ri->getRaster();
    if (!from) return texture;
    texture.size    = from->getSize();
    texture.content = hashOf(from);
    texture.paint   = [=](const TRaster32P &ras) {
      if (const TRaster32P from32 = from)
        ras->copy(from32);
      else
        TRop::convert(ras, from);
    };
    subsampling = ri->getSubsampling();
    offset      = ri->getOffset();
  } else if (const TToonzImageP ti = image) {
    const TRasterCM32P from = ti->getRaster();
    if (!from) return texture;
    TPalette *palette       = ti->getPalette();
    if (!palette) return texture;
    const int frame = player.m_frame;
    texture.size    = from->getSize();
    texture.content = hashOf(TRasterP(from));
    {
      const PaletteAt at(palette, frame);
      for (int i = 0; i < palette->getStyleCount(); ++i)
        texture.content =
            hashOf(palette->getStyle(i)->getAverageColor(), texture.content);
    }
    texture.paint = [=](const TRaster32P &ras) {
      const PaletteAt at(palette, frame);
      TRop::convert(ras, from, palette);
    };
    subsampling = ti->getSubsampling();
    offset      = ti->getOffset();
  } else
    return texture;
  texture.toImage =
      TScale(subsampling) *
      TTranslation(convert(offset) -
                   TPointD(0.5 * texture.size.lx, 0.5 * texture.size.ly));
  return texture;
}

// The onion skin's colour in a picture that is to be drawn \p opacity
// opaque, as on a vector image.
void tint(const TRaster32P &ras, const TPixel32 &color, double opacity) {
  const double k = (1 - opacity) / 255;
  for (int y = 0; y < ras->getLy(); ++y) {
    TPixel32 *end = ras->pixels(y) + ras->getLx();
    for (TPixel32 *pix = ras->pixels(y); pix != end; ++pix) {
      const auto mix = [&](int c, int tone) {
        return std::min((int)pix->m, tround(c + k * tone * pix->m));
      };
      pix->r = mix(pix->r, color.r);
      pix->g = mix(pix->g, color.g);
      pix->b = mix(pix->b, color.b);
    }
  }
}

}  // namespace

//-----------------------------------------------------------------------------

void StageMesh::draw(TCanvas &canvas, TMeshImage *mi,
                     const Stage::Player &player,
                     const ImagePainter::VisualSettings &vs,
                     const TAffine &viewAff) {
  static const double soMin[4]  = {0.0, 0.0, 0.0, 0.6};  // black
  static const double soMax[4]  = {1.0, 1.0, 1.0, 0.6};  // white
  static const double rigMin[4] = {0.0, 1.0, 0.0, 0.6};  // green
  static const double rigMax[4] = {1.0, 0.0, 0.0, 0.6};  // red

  // Onion skins of meshes are not shown
  if (player.m_onionSkinDistance != c_noOnionSkin &&
      player.m_onionSkinDistance != 0)
    return;

  const PlasticVisualSettings &pvs = vs.m_plasticVisualSettings;

  const TPointD dpi(player.m_sl->getDpi(player.m_fid, 0));
  assert(dpi.x != 0.0 && dpi.y != 0.0);
  const TAffine worldToMesh =
      TScale(dpi.x / Stage::inch, dpi.y / Stage::inch);
  const TAffine meshToWorld =
      player.m_placement * TScale(Stage::inch / dpi.x, Stage::inch / dpi.y);

  // The deformation, if it is to be shown
  const PlasticDeformerDataGroup *group = nullptr;
  if (pvs.m_applyPlasticDeformation && player.m_column >= 0 &&
      player.m_xsh->getColumn(player.m_column) != pvs.m_showOriginalColumn) {
    TStageObject *object = player.m_xsh->getStageObject(
        TStageObjectId::ColumnId(player.m_column));
    if (const PlasticSkeletonDeformationP &deformation =
            object->getPlasticSkeletonDeformation()) {
      const double frame = object->paramsTime(player.m_frame);
      group              = PlasticDeformerStorage::instance()->process(
          frame, mi, deformation.getPointer(), deformation->skeletonId(frame),
          worldToMesh);
    }
  }

  canvas.save();
  canvas.concat(toCanvas(viewAff * meshToWorld));

  if (pvs.m_drawSO) {
    // (without a deformation there is no order to show: all in the middle)
    const Ramp ramp(group ? group->m_soMin : 0, group ? group->m_soMax : 0,
                    soMin, soMax);
    drawFaces(canvas, *mi, group, [&](int f, int, int m) {
      return ramp(group ? group->m_datas[m].m_so[f] : 0);
    });
  }
  if (pvs.m_drawRigidity) {
    const Ramp ramp(1.0, 1e4, rigMin, rigMax);
    drawFaces(canvas, *mi, group, [&](int, int v, int m) {
      return ramp(mi->meshes()[m]->vertex(v).P().rigidity);
    });
  }
  if (pvs.m_drawMeshesWireframe)
    drawEdges(canvas, *mi, group,
              TCanvasColor(0.f, 1.f, 0.f,
                           (float)(0.7 * player.m_opacity / 255.0)));

  canvas.restore();
}

//-----------------------------------------------------------------------------

bool StageMesh::drawDeformed(TCanvas &canvas, TStageObject *obj,
                             const Stage::Player &player,
                             const TAffine &viewAff,
                             Stage::RasterCopies *textures, int textureSet) {
  // The mesh and its deformation, the parent column's
  const TXshCell &cell =
      player.m_xsh->getCell(player.m_frame, obj->getParent().getIndex());
  TXshSimpleLevel *meshLevel = cell.getSimpleLevel();
  if (!meshLevel) return true;
  const TMeshImageP mi = meshLevel->getFrame(cell.getFrameId(), false);
  if (!mi) return true;

  TStageObject *parent = player.m_xsh->getStageObject(obj->getParent());
  const PlasticSkeletonDeformationP &deformation =
      parent->getPlasticSkeletonDeformation();
  if (!deformation) return true;
  const double frame = parent->paramsTime(player.m_frame);

  // From one's coordinates to the other's
  const TPointD meshDpi(meshLevel->getDpi(cell.getFrameId(), 0));
  assert(meshDpi.x != 0.0 && meshDpi.y != 0.0);
  TPointD dpi(player.m_sl ? player.m_sl->getDpi(player.m_fid, 0) : TPointD());
  if (dpi.x == 0.0 || dpi.y == 0.0 || player.m_sl->getType() == PLI_XSHLEVEL)
    dpi.x = dpi.y = Stage::inch;

  const TAffine imageToMeshColumn = obj->getLocalPlacement(player.m_frame);
  if (std::fabs(imageToMeshColumn.det()) < 1e-6) return true;
  const TAffine meshColumnToImage = imageToMeshColumn.inv();
  const TAffine meshToColumn =
      TScale(Stage::inch / meshDpi.x, Stage::inch / meshDpi.y);
  const TAffine meshToWorld =
      player.m_placement * meshColumnToImage * meshToColumn;
  const TAffine worldToImage = TScale(dpi.x / Stage::inch, dpi.y / Stage::inch);
  const TAffine meshToImage  = worldToImage * meshColumnToImage * meshToColumn;

  // The picture, with a transparent pixel all round: clamped at its edges it
  // is transparent beyond them.
  const double scale =
      std::sqrt(std::fabs((viewAff * player.m_placement).det() /
                          worldToImage.det() * canvas.transform().det()));
  const Texture texture = textureOf(player, scale);
  if (texture.size.lx <= 0 || texture.size.ly <= 0) return true;

  // How opaque it is, and the onion skin's colour
  double opacity = 1;
  bool isTinted  = false;
  TPixel32 onion;
  if (player.m_onionSkinDistance != c_noOnionSkin) {
    if (player.m_onionSkinDistance != 0) {
      TPixel32 front, back;
      bool inksOnly;
      Preferences::instance()->getOnionData(front, back, inksOnly);
      opacity = player.m_onionSkinOpacity >= 0.0
                    ? player.m_onionSkinOpacity
                    : 1.0 - OnionSkinMask::getOnionSkinFade(
                                player.m_onionSkinDistance);
      onion    = player.m_onionSkinDistance < 0 ? back : front;
      isTinted = true;
    }
  } else
    opacity = player.m_opacity / 255.0;

  const PlasticDeformerDataGroup *group =
      PlasticDeformerStorage::instance()->process(
          frame, mi.getPointer(), deformation.getPointer(),
          deformation->skeletonId(frame),
          TScale(meshDpi.x / Stage::inch, meshDpi.y / Stage::inch));

  TCanvasMesh mesh;
  mesh.mode = TCanvasMesh::Mode::Triangles;
  forEachFace(*mi, group, [&](int f, int m) {
    const TTextureMesh &from = *mi->meshes()[m];
    int v[3];
    from.faceVertices(f, v[0], v[1], v[2]);
    for (int i : v) {
      mesh.positions.push_back(vertexAt(from, group, m, i));
      mesh.uvs.push_back(toCanvas(meshToImage * from.vertex(i).P()));
    }
  });
  if (!mesh.isValid()) return true;

  const TDimension size(texture.size.lx + 2, texture.size.ly + 2);
  const auto paintTexture = [&](const TRaster32P &ras) {
    ras->clear();
    texture.paint(ras->extract(1, 1, texture.size.lx, texture.size.ly));
    if (isTinted) tint(ras, onion, opacity);
  };
  std::uint64_t content = texture.content;
  if (content && isTinted) content = hashOf(opacity, hashOf(onion, content));
  std::shared_ptr<const TRasterP> kept;
  if (textures) {
    // one for each column and drawing, whatever the frame
    const TXshCell &own =
        player.m_xsh->getCell(player.m_frame, player.m_column);
    const void *level = own.m_level.getPointer();
    const int which[] = {own.getFrameId().getNumber(), player.m_column,
                         player.m_onionSkinDistance, textureSet};
    kept = textures->getTexture(hashOf(level, hashOf(which)), content, size,
                                paintTexture);
  }
  TRaster32P padded;
  if (kept)
    padded = *kept;
  else {
    padded = TRaster32P(size);
    paintTexture(padded);
  }

  padded->lock();
  TCanvasPaint paint(TCanvasColor(1.f, 1.f, 1.f, (float)opacity));
  TCanvasShader &shader      = paint.shader;
  shader.kind                = TCanvasShader::Kind::Image;
  shader.image.pixels        = padded->getRawData();
  shader.image.width         = padded->getLx();
  shader.image.height        = padded->getLy();
  shader.image.rowBytes      = std::ptrdiff_t(padded->getWrap()) * 4;
  shader.image.premultiplied = true;
  shader.image.content       = content;
  if (textures)  // (without, whoever keeps the image copies it)
    shader.image.keepAlive =
        kept ? std::shared_ptr<const void>(kept, padded->getRawData())
             : std::make_shared<TRaster32P>(padded);
  shader.imageToLocal        = toCanvas(texture.toImage * TTranslation(-1, -1));
  shader.tile                = TCanvasTile::Clamp;
  shader.filter              = TCanvasFilter::Linear;

  canvas.save();
  canvas.concat(toCanvas(viewAff * meshToWorld));
  canvas.drawMesh(mesh, paint);
  canvas.restore();
  padded->unlock();
  return !textures || kept;
}
