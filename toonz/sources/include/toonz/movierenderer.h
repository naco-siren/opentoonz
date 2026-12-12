#pragma once

#ifndef MOVIERENDERER_INCLUDED
#define MOVIERENDERER_INCLUDED

#include "trenderer.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//=================================================================================

//  Forward declarations

class TFilePath;
class TRenderer;
class ToonzScene;

//=================================================================================

//=========================================================
//
//    MovieRenderer
//
//---------------------------------------------------------

/*!
MovieRenderer is the high-level API class responsible for rendering
Toonz scenes into movies.
In a more generic view, the term 'movie' represents here a generic sequence
of images, which may even be kept in memory rather than written to file.
*/

class DVAPI MovieRenderer final {

  class Imp;
  Imp *m_imp;

public:
  class Listener {
  public:
    virtual bool onFrameCompleted(int frame) = 0;
    virtual bool onFrameFailed(int frame, TException &e) = 0;
    virtual void onSequenceCompleted(const TFilePath &fp) = 0;
    //! Called instead of onSequenceCompleted() when a frame failed to
    //! compute: the render has ended all the same (known issue 54).
    virtual void onSequenceFailed(const TFilePath &fp) {}
    //! The frame's rasters as the image writer gets them (after gamma,
    //! 64-to-32-bit conversion, watermark, scene numbering; right is null
    //! but for a stereoscopic output), just before onFrameCompleted() for
    //! the same frame and on the same thread. With setWriteFiles(false),
    //! what the writer of the output path's format would get (step 11d).
    virtual void onFrameRasters(int frame, const TRasterP &left,
                                const TRasterP &right) {}
    virtual ~Listener() {}
  };

public:
  MovieRenderer(ToonzScene *scene, const TFilePath &moviePath,
                int threadCount = 1, bool cacheResults = true);

  ~MovieRenderer();

  void setRenderSettings(const TRenderSettings &renderData);
  void setDpi(double xDpi, double yDpi);

  void addListener(Listener *listener);

  //! false: nothing is written, the frames only go to the listeners'
  //! onFrameRasters(), post-processed for the output path's format. Before
  //! start(); true by default.
  void setWriteFiles(bool on);

  void enablePrecomputing(bool on);
  bool isPrecomputingEnabled() const;

  TRenderer *getTRenderer();

  void addFrame(double frame, const TFxPair &fx);

  void start();

public:
  //! Stops the render (it was a Qt slot nothing connected to).
  void onCanceled();

private:
  // not implemented
  MovieRenderer(const MovieRenderer &);
  MovieRenderer &operator=(const MovieRenderer &);
};

#endif
