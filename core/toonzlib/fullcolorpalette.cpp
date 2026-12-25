

#include "toonz/fullcolorpalette.h"
#include "toonz/tscenehandlecore.h"
#include "toonz/toonzscene.h"
#include "toonz/toonzfolders.h"
#include "toonz/tproject.h"
#include "tsystem.h"
#include "tstream.h"
#include "tpalette.h"

#include <cstdio>
#include <random>
#include "tconvert.h"

namespace {

// The palette written to a file of its own beside the destination, then put
// in its place at once (a QTemporaryDir and a QSaveFile until step 17e): a
// reader never sees half a file, and a failed save leaves the old one.
void writePaletteFile(const TFilePath &path, TPalette *palette) {
  if (!TSystem::touchParentDir(path))
    throw TSystemException(path, "Could not create the palette folder.");

  static const char chars[] =
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
  std::random_device device;
  std::mt19937 random(device());
  std::uniform_int_distribution<int> pick(0, 61);
  TFilePath snapshot;
  for (int attempt = 0; attempt < 100 && snapshot.isEmpty(); ++attempt) {
    std::wstring name = L"." + path.getWideName() + L"-";
    for (int k = 0; k < 6; ++k) name += wchar_t(chars[pick(random)]);
    TFilePath candidate = path.getParentDir() + (name + L".tpl");
    if (!TFileStatus(candidate).doesExist()) snapshot = candidate;
  }
  if (snapshot.isEmpty())
    throw TSystemException(path, "Could not name the palette snapshot.");

  try {
    {
      TOStream os(snapshot);
      if (!os)
        throw TSystemException(path, "Could not write the palette snapshot.");
      os << palette;
      if (!os.checkStatus())
        throw TSystemException(path, "Could not finish the palette snapshot.");
    }
    TSystem::replaceFile(path, snapshot);
  } catch (...) {
    try {
      if (TFileStatus(snapshot).doesExist()) TSystem::deleteFile(snapshot);
    } catch (...) {
    }
    throw;
  }
}

}  // namespace

//==================================================
//
// FullColorPalette
//
//==================================================

FullColorPalette::FullColorPalette()
    : m_fullcolorPalettePath("+palettes\\Raster_Drawing_Palette.tpl")
    , m_palette(0) {}

//----------------------------------------------------

FullColorPalette *FullColorPalette::instance() {
  static FullColorPalette _instance;
  return &_instance;
}

//----------------------------------------------------

FullColorPalette::~FullColorPalette() { clear(); }

//----------------------------------------------------

void FullColorPalette::clear() {
  if (m_palette) m_palette->release();
  m_palette = 0;
}

//----------------------------------------------------

bool FullColorPalette::getDirtyFlag() const {
  return m_palette && m_palette->getDirtyFlag();
}

//----------------------------------------------------

TPalette *FullColorPalette::getPalette(ToonzScene *scene) {
  if (m_palette) return m_palette;
  m_palette = new TPalette();
  m_palette->addRef();
  TFilePath fullPath = getDefaultPalettePath();
  if (scene && scene->getProject() &&
      scene->getProject()->getFolderIndex("palettes") >= 0) {
    fullPath = scene->decodeFilePath(m_fullcolorPalettePath);
    if (!TSystem::doesExistFileOrLevel(fullPath)) {
      // Read the legacy project palette, but save under the current name.
      fullPath =
          scene->decodeFilePath(TFilePath("+palettes\\fullcolorPalette.tpl"));
    }
  }
  if (!TSystem::doesExistFileOrLevel(fullPath)) {
    fullPath = getDefaultPalettePath();
  }
  if (TSystem::doesExistFileOrLevel(fullPath)) {
    try {
      TIStream is(fullPath);
      std::string tagName;
      if (!is || !is.matchTag(tagName) || tagName != "palette")
        throw TException("Invalid raster palette.");
      TPaletteP loaded(new TPalette());
      loaded->loadData(is);
      if (!is.matchEndTag() || loaded->getStyleCount() < 2 ||
          !loaded->getStylePage(0) || !loaded->getStylePage(1))
        throw TException("The raster palette is missing its base styles.");
      loaded->addRef();
      m_palette->release();
      m_palette = loaded.getPointer();
    } catch (...) {
      std::fprintf(stderr, "Could not load raster palette: \"%s\"\n",
                   ::to_string(fullPath.getWideString()).c_str());
    }
  }
  m_palette->setPaletteName(L"Raster Drawing Palette");

  return m_palette;
}

//----------------------------------------------------

void FullColorPalette::savePalette(ToonzScene *scene) {
  if (!getDirtyFlag()) return;
  if (!scene || !scene->getProject() ||
      scene->getProject()->getFolderIndex("palettes") < 0)
    throw TSystemException("The project has no palettes folder.");

  writePaletteFile(scene->decodeFilePath(m_fullcolorPalettePath), m_palette);
  m_palette->setDirtyFlag(false);
}

//----------------------------------------------------

TFilePath FullColorPalette::getDefaultPalettePath() const {
  return ToonzFolder::getStudioPaletteFolder() +
         "Global Palettes\\Default Palettes\\Raster_Drawing_Palette.tpl";
}

//----------------------------------------------------

void FullColorPalette::saveAsDefault(TPalette *palette) {
  if (!palette) return;
  writePaletteFile(getDefaultPalettePath(), palette);
}
