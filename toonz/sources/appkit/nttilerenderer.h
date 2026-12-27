#pragma once

#import <Metal/Metal.h>

#include "shell/shellviewport.h"

#include <map>
#include <mutex>
#include <vector>

// Keeps the tiles of a ShellViewport's picture as Metal textures and puts the
// picture together from them (section 8 of
// doc/nexttoonz_native_shell_tools.md). Nothing here knows of a window.
class NTTileRenderer final : public ViewerPicture::TileStore {
public:
  NTTileRenderer();
  ~NTTileRenderer();
  NTTileRenderer(const NTTileRenderer &)            = delete;
  NTTileRenderer &operator=(const NTTileRenderer &) = delete;

  // None where there is no Metal: nothing can be shown then.
  id<MTLDevice> device() const { return m_device; }
  id<MTLCommandQueue> queue() const { return m_queue; }

  // Has \p tiles drawn on \p to, a render target of kPixelFormat whose
  // bottom left corner is the view's, and returns the commands, which are
  // still to be committed.
  id<MTLCommandBuffer> draw(const std::vector<ShellViewport::Shown> &tiles,
                            TPixel32 background, id<MTLTexture> to);
  static constexpr MTLPixelFormat kPixelFormat =
      MTLPixelFormatBGRA8Unorm;  // TPixel32 here

  void make(int id, const TRaster32P &pixels) override;
  void change(int id, const TRect &where, const TRaster32P &pixels) override;
  void drop(int id) override;

private:
  struct Change {
    id<MTLTexture> tile;
    id<MTLBuffer> pixels;
    size_t rowBytes;
    TRect where;
  };
  id<MTLDevice> m_device;
  id<MTLCommandQueue> m_queue;
  id<MTLRenderPipelineState> m_forScene, m_forTool;
  std::mutex m_mutex;  // m_tiles
  std::map<int, id<MTLTexture>> m_tiles;
  std::vector<Change> m_changes;  // to go to the graphics card first
};
