#ifndef PNG2BITMAP_H
#define PNG2BITMAP_H

#include "image-loader.h"

class PngLoader : public ImageLoader {
public:
    int32_t load(ImageData *dst, void *srcPng, size_t srcPngSize) override;
};

#endif
