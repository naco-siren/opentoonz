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
#include "tvectorrasterizer.h"
#include "tvectorrenderdata.h"

#include "ext/plasticdeformerstorage.h"
#include "ext/plasticskeletondeformation.h"
#include "ext/plasticvisualsettings.h"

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
  TRaster32P raster;  // premultiplied
  TAffine toImage;    // from its pixels to the image's coordinates
};

// The scale at which something as large as \p box is drawn on a raster, for
// a view \p scale large.
double textureScale(const TRectD &box, double scale) {
  return std::min({scale, kMaxTexture / std::max(1.0, box.getLx()),
                   kMaxTexture / std::max(1.0, box.getLy())});
}

// A raster over \p box, and the affine from the image to its pixels.
Texture overBox(const TRectD &box, double scale, TAffine &toPixels) {
  Texture texture;
  texture.raster = TRaster32P(std::max(1, tceil(box.getLx() * scale)),
                              std::max(1, tceil(box.getLy() * scale)));
  texture.raster->clear();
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
    ImagePainter::VisualSettings vs;
    vs.m_plasticVisualSettings.m_drawMeshesWireframe = false;
    const TPointD centre = texture.raster->getCenterD();
    ToonzScene::drawFrame(texture.raster,
                          TTranslation(-centre) * toPixels * toCamera, vs,
                          false, [&](Stage::RasterPainter &painter) {
                            Stage::visit(painter, xsh->getScene(), xsh, frame);
                          });
    return texture;
  }

  const TImageP image = player.m_sl->getFrame(player.m_fid, false);
  if (const TVectorImageP vi = image) {
    const TRectD box = vi->getBBox().enlarge(1.0 / std::max(scale, 1e-6));
    if (vi->getStrokeCount() == 0 || box.isEmpty()) return texture;
    TAffine toPixels;
    texture = overBox(box, textureScale(box, scale), toPixels);
    TPalette *palette  = vi->getPalette();
    const int oldFrame = palette->getFrame();
    palette->setFrame(player.m_frame);
    TVectorRenderData rd(TVectorRenderData::ProductionSettings(), toPixels,
                         TRect(), palette);
    TVectorRasterizer::draw(texture.raster, vi.getPointer(), rd);
    palette->setFrame(oldFrame);
    return texture;
  }

  int subsampling = 1;
  TPoint offset;
  if (const TRasterImageP ri = image) {
    const TRasterP from = ri->getRaster();
    texture.raster      = from;
    if (!texture.raster) {
      texture.raster = TRaster32P(from->getSize());
      TRop::convert(texture.raster, from);
    }
    subsampling = ri->getSubsampling();
    offset      = ri->getOffset();
  } else if (const TToonzImageP ti = image) {
    const TRasterCM32P from = ti->getRaster();
    TPalette *palette       = ti->getPalette();
    if (!palette) return texture;
    texture.raster     = TRaster32P(from->getSize());
    const int oldFrame = palette->getFrame();
    palette->setFrame(player.m_frame);
    TRop::convert(texture.raster, from, palette);
    palette->setFrame(oldFrame);
    subsampling = ti->getSubsampling();
    offset      = ti->getOffset();
  } else
    return texture;
  texture.toImage =
      TScale(subsampling) *
      TTranslation(convert(offset) - texture.raster->getCenterD());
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

void StageMesh::drawDeformed(TCanvas &canvas, TStageObject *obj,
                             const Stage::Player &player,
                             const TAffine &viewAff) {
  // The mesh and its deformation, the parent column's
  const TXshCell &cell =
      player.m_xsh->getCell(player.m_frame, obj->getParent().getIndex());
  TXshSimpleLevel *meshLevel = cell.getSimpleLevel();
  if (!meshLevel) return;
  const TMeshImageP mi = meshLevel->getFrame(cell.getFrameId(), false);
  if (!mi) return;

  TStageObject *parent = player.m_xsh->getStageObject(obj->getParent());
  const PlasticSkeletonDeformationP &deformation =
      parent->getPlasticSkeletonDeformation();
  if (!deformation) return;
  const double frame = parent->paramsTime(player.m_frame);

  // From one's coordinates to the other's
  const TPointD meshDpi(meshLevel->getDpi(cell.getFrameId(), 0));
  assert(meshDpi.x != 0.0 && meshDpi.y != 0.0);
  TPointD dpi(player.m_sl ? player.m_sl->getDpi(player.m_fid, 0) : TPointD());
  if (dpi.x == 0.0 || dpi.y == 0.0 || player.m_sl->getType() == PLI_XSHLEVEL)
    dpi.x = dpi.y = Stage::inch;

  const TAffine imageToMeshColumn = obj->getLocalPlacement(player.m_frame);
  if (std::fabs(imageToMeshColumn.det()) < 1e-6) return;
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
  if (!texture.raster) return;
  TRaster32P padded(texture.raster->getLx() + 2, texture.raster->getLy() + 2);
  padded->clear();
  padded->extract(1, 1, texture.raster->getLx(), texture.raster->getLy())
      ->copy(texture.raster);

  // How opaque it is, and the onion skin's colour
  double opacity = 1;
  if (player.m_onionSkinDistance != c_noOnionSkin) {
    if (player.m_onionSkinDistance != 0) {
      TPixel32 front, back;
      bool inksOnly;
      Preferences::instance()->getOnionData(front, back, inksOnly);
      opacity = player.m_onionSkinOpacity >= 0.0
                    ? player.m_onionSkinOpacity
                    : 1.0 - OnionSkinMask::getOnionSkinFade(
                                player.m_onionSkinDistance);
      tint(padded, player.m_onionSkinDistance < 0 ? back : front, opacity);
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
  if (!mesh.isValid()) return;

  padded->lock();
  TCanvasPaint paint(TCanvasColor(1.f, 1.f, 1.f, (float)opacity));
  TCanvasShader &shader      = paint.shader;
  shader.kind                = TCanvasShader::Kind::Image;
  shader.image.pixels        = padded->getRawData();
  shader.image.width         = padded->getLx();
  shader.image.height        = padded->getLy();
  shader.image.rowBytes      = std::ptrdiff_t(padded->getWrap()) * 4;
  shader.image.premultiplied = true;
  shader.imageToLocal        = toCanvas(texture.toImage * TTranslation(-1, -1));
  shader.tile                = TCanvasTile::Clamp;
  shader.filter              = TCanvasFilter::Linear;

  canvas.save();
  canvas.concat(toCanvas(viewAff * meshToWorld));
  canvas.drawMesh(mesh, paint);
  canvas.restore();
  padded->unlock();
}
