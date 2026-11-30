#include <iostream>
#include "tspl-image-from-file.h"

ImageData* tsplImageFromFile(
    const char *pngFileName
)
{
    ImageData srgb8;
    PngLoader png;
    int r = png.loadFile(&srgb8, pngFileName);
    if (r < 0)
        return nullptr;
    ImageData* tsplBitmap = new ImageData;
    sRgb82TsplBitmap(*tsplBitmap, srgb8);
    return tsplBitmap;
}
