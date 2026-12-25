#pragma once

#ifndef TOFFLINEGL_INCLUDED
#define TOFFLINEGL_INCLUDED

#include <memory>

#include "tgl.h"

#undef DVAPI
#undef DVVAR

// Defined in tnzglview since step 8c of doc/nexttoonz_core_noqt.md, so
// exported by it: with TVRENDER_EXPORTS, which tnzcore's own classes also
// use, MSVC would take those for tnzglview's too.
#ifdef TNZGLVIEW_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TVectorRenderData;
class TVectorImageP;
class TRasterImageP;

//------------------------------------------------------

class DVAPI TGLContextManager {
public:
  virtual void store()   = 0;
  virtual void restore() = 0;
};

//------------------------------------------------------

class DVAPI TOfflineGL {
public:
  class Imp {
  protected:
    int m_lx, m_ly;

  public:
    Imp(int lx, int ly) : m_lx(lx), m_ly(ly) {}
    virtual ~Imp(){};
    virtual void makeCurrent() = 0;
    virtual void doneCurrent() = 0;  // Da implementare in Imp
    virtual void createContext(TDimension rasterSize,
                               std::shared_ptr<Imp> shared) = 0;
    virtual void getRaster(TRaster32P)                      = 0;
    // A new frame buffer of this size in place of the old one, on the same
    // context, current afterwards; false if the implementation cannot.
    virtual bool renewFramebuffer(TDimension) { return false; }
    virtual int getLx() const { return m_lx; }
    virtual int getLy() const { return m_ly; }
  };
  typedef std::shared_ptr<Imp> ImpGenerator(const TDimension &dim,
                                            std::shared_ptr<Imp> shared);
  static ImpGenerator *defineImpGenerator(ImpGenerator *impGenerator);

  TOfflineGL(TDimension dim, const TOfflineGL *shared = 0);
  TOfflineGL(const TRaster32P &raster, const TOfflineGL *shared = 0);

  ~TOfflineGL();

  void makeCurrent();
  void doneCurrent();

  static void setContextManager(TGLContextManager *contextManager);

  void initMatrix();

  // A new frame buffer of this size, as a TOfflineGL of that size made now
  // would have, on this one's context, whose state is kept: makes it
  // current and sets the matrices as the constructor does. False (nothing
  // done) if the implementation cannot: make a new TOfflineGL then. Known
  // issue 159: making a context costs far more than a frame buffer.
  bool renewFramebuffer(TDimension dim);

  void clear(TPixel32 color);

  void draw(TVectorImageP image, const TVectorRenderData &rd,
            bool doInitMatrix = false);

  void draw(TRasterImageP image, const TAffine &aff, bool doInitMatrix = false);

  void flush();

  TRaster32P getRaster();  // Ritorna il raster copiandolo dal buffer offline
  void getRaster(TRaster32P raster);
  void getRaster(TRasterP raster);

  int getLx() const;
  int getLy() const;
  TDimension getSize() const { return TDimension(getLx(), getLy()); };
  TRect getBounds() const { return TRect(0, 0, getLx() - 1, getLy() - 1); };

  static TOfflineGL *getStock(TDimension dim);
  // si usa cosi': TOfflineGL *ogl = TOfflineGL::getStock(d);
  // non bisogna liberare ogl
  std::shared_ptr<Imp> m_imp;

private:
private:
  // not implemented
  TOfflineGL(const TOfflineGL &);
  TOfflineGL &operator=(const TOfflineGL &);
};

#endif
