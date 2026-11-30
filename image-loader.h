#ifndef IMAGE2BITMAP_H
#define IMAGE2BITMAP_H

#include <cstdint>
#include <vector>

/**
 *
 * Usage template:
 * { // anonymous block to destroy objects
 *   ImageData srgb8;
 *   PngLoader png;
 *   png.loadFile(&srgb8, pngFileName);
 *   ImageData tsplBitmap;
 *   sRgb82TsplBitmap(tsplBitmap, srgb8);
 *  }
 *
 * or
 * ImageData* p = tsplImageFromFile(pngFileName);
 * delete p;
 */

class Rgb8 {
public:
    uint8_t r, g, b;
};

class SRgb8 {
public:
    uint8_t r, g, b, s;
};

class ImageData {
public:
    void *buffer;
    uint32_t width;
    uint32_t height;
    uint8_t bytesPerPixel;
    bool is16bits;  // default 8 bit per channel
    ImageData();
    ImageData(const ImageData& copy);
    ImageData(void *data, uint32_t width, uint32_t height, uint8_t bytesPerPixel, bool is16bits);
    ~ImageData();
    uint32_t widthInBytes();
    uint32_t size();
};

class ImageLoader {
public:
    virtual int load(ImageData *dst, void *src, size_t srcSize) = 0;
    int loadFile(ImageData *dst, const char* fileName);
};

void sRgb82TsplBitmap(
    ImageData &dstMonochrome,
    const ImageData& srcSRgb8
);

#endif
