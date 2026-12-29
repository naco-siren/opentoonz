#pragma once

#ifndef PALETTECMD_INCLUDED
#define PALETTECMD_INCLUDED

#include <set>
#include <vector>
#include "tpalette.h"

#undef DVAPI
#undef DVVAR
#ifdef TOONZLIB_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

class TPaletteHandleCore;
class TXsheet;
class TXshSimpleLevel;
class ToonzScene;

/*!Find all level with palette \b palette. Set \b row and \b column with first
         cell which contain a simil level.*/
DVAPI void findPaletteLevels(std::set<TXshSimpleLevel *> &levels, int &rowIndex,
                             int &columnIndex, TPalette *palette,
                             TXsheet *xsheet);

DVAPI bool isStyleUsed(const TImageP image, int styleId);
DVAPI bool areStylesUsed(const std::set<TXshSimpleLevel *> levels,
                         const std::vector<int> styleIds);

namespace PaletteCmd {

DVAPI void arrangeStyles(TPaletteHandleCore *paletteHandle, int dstPageIndex,
                         int dstIndexInPage, int srcPageIndex,
                         const std::set<int> &srcIndicesInPage);

DVAPI void createStyle(TPaletteHandleCore *paletteHandle, TPalette::Page *page);

DVAPI void addStyles(TPaletteHandleCore *paletteHandle, int pageIndex,
                     int indexInPage, const std::vector<TColorStyle *> &styles);

/*!
  \brief    Erases <I>image entities</I> whose style is any of the specified
  ones.
  \details  This function applies to <I>all objects contained in the images of a
  level</I>;
            for example, all strokes and regions of the <TT>TVectorImage</TT>s
  in a level.

  \remark   This command does not provide an undo for level types whose images
  are raster-based
            (specifically, fullcolor and TLV images), due to memory occupation
  concerns.
*/

DVAPI void eraseStyles(const std::set<TXshSimpleLevel *> &levels,
                       const std::vector<int> &styleIds);

// se name == L"" viene generato un nome univoco ('page N')
DVAPI void addPage(TPaletteHandleCore *paletteHandle, std::wstring name = L"",
                   bool withUndo = true);

DVAPI void destroyPage(TPaletteHandleCore *paletteHandle, int pageIndex);

enum ColorModelPltBehavior {
  KeepColorModelPlt = 0,
  ReplaceColorModelPlt,
  AddColorModelPlt
};

enum ColorModelRasterPickType {
  PickEveryColors = 0,
  IntegrateSimilarColors,
  PickColorChipGrid
};

enum ColorChipOrder { UpperLeft = 0, LowerLeft, LeftUpper };

struct ColorModelLoadingConfiguration {
  ColorModelPltBehavior behavior          = ReplaceColorModelPlt;
  ColorModelRasterPickType rasterPickType = PickEveryColors;
  TPixel32 gridColor                      = TPixel::Magenta;
  int gridLineWidth                       = 1;
  ColorChipOrder colorChipOrder           = UpperLeft;
};

DVAPI int loadReferenceImage(
    TPaletteHandleCore *paletteHandle, const ColorModelLoadingConfiguration &config,
    const TFilePath &_fp, ToonzScene *scene,
    const std::vector<int> &frames = std::vector<int>());

DVAPI void removeReferenceImage(TPaletteHandleCore *paletteHandle);

DVAPI void movePalettePage(TPaletteHandleCore *paletteHandle, int srcIndex,
                           int dstIndex);

DVAPI void renamePalettePage(TPaletteHandleCore *paletteHandle, int pageIndex,
                             const std::wstring &newName);

DVAPI void renamePaletteStyle(TPaletteHandleCore *paletteHandle,
                              const std::wstring &newName);

/*!
  Notes that a style of the handle's palette was \b oldStyle and is \b newStyle
  now: color, parameters, name and whether it was edited after being linked to
  the studio palette. The style is not changed here: who drags a color changes
  it at every step, and calls this once at the end.
*/
DVAPI void addStyleChangedUndo(TPaletteHandleCore *paletteHandle, int styleId,
                               const TColorStyle &oldStyle,
                               const TColorStyle &newStyle);

/* called in ColorModelViewer::pick() - move selected style after current style */
DVAPI void organizePaletteStyle(TPaletteHandleCore *paletteHandle, int styleId,
                                const TColorStyle::PickedPosition &point,
                                int oldStyleId);

/*
called in ColorModelViewer::repickFromColorModel().
Pick color from the img for all styles with "picked position" value.
*/
DVAPI void pickColorByUsingPickedPosition(TPaletteHandleCore *paletteHandle,
                                          TImageP img, int frame);

}  // namespace PaletteCmd

#endif
