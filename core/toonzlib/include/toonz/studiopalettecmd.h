#pragma once

#include "tcommon.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TFilePath;
class TPalette;
class TPaletteHandleCore;
class TXshLevelHandleCore;
class TXsheetHandleCore;
class TXshSimpleLevel;

namespace StudioPaletteCmd {

DVAPI void loadIntoCurrentPalette(TPaletteHandleCore *paletteHandle,
                                  const TFilePath &fp);
DVAPI void loadIntoCurrentPalette(TPaletteHandleCore *paletteHandle,
                                  TPalette *palette);

DVAPI void loadIntoCurrentPalette(TPaletteHandleCore *paletteHandle,
                                  TPalette *palette,
                                  TXshLevelHandleCore *currentLevelHandle,
                                  int tolerance);

DVAPI void mergeIntoCurrentPalette(TPaletteHandleCore *paletteHandle,
                                   const TFilePath &fp);
DVAPI void mergeIntoCurrentPalette(TPaletteHandleCore *paletteHandle,
                                   TPalette *palette);

DVAPI void replaceWithCurrentPalette(TPaletteHandleCore *paletteHandle,
                                     TPaletteHandleCore *stdPaletteHandle,
                                     const TFilePath &fp);

DVAPI void updateAllLinkedStyles(TPaletteHandleCore *paletteHandle,
                                 TXsheetHandleCore *xsheetHandle);

DVAPI void deletePalette(const TFilePath &fp);
DVAPI void movePalette(const TFilePath &dstPath, const TFilePath &srcPath);
DVAPI TFilePath createPalette(const TFilePath &folderPath,
                              std::string paletteName, const TPalette *palette);

DVAPI TFilePath addFolder(const TFilePath &parentFolderPath);
DVAPI void deleteFolder(const TFilePath &folderPath);

DVAPI void scanPalettes(const TFilePath &folder, const TFilePath &sourcePath);
}
