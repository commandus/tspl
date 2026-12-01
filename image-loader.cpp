#include <filesystem>
#include <fstream>
#include <cstring>
#include "image-loader.h"

ImageData::ImageData()
    : buffer(nullptr), width(0), height(0), bytesPerPixel(0), is16bits(false)
{
}

ImageData::ImageData(
    void *src,
    uint32_t w,
    uint32_t h,
    uint8_t bp,
    bool is16
)
    : buffer(src), width(w), height(h), bytesPerPixel(bp), is16bits(is16)
{
}

ImageData::ImageData(
    const ImageData& copy
)
    : buffer(copy.buffer), width(copy.width), height(copy.height), bytesPerPixel(copy.bytesPerPixel), is16bits(copy.is16bits)
{
}

ImageData::~ImageData() {
    if (buffer)
        free(buffer);
}

uint32_t ImageData::size() {
    return (uint32_t) widthInBytes() * height;
}

uint32_t ImageData::widthInBytes() {
    return (uint32_t) (width + 7) / 8;
}

int32_t ImageLoader::loadFile(
    ImageData *dst,
    const char* fileName
) {
    // Get size of file to know how much memory to allocate
    std::error_code ec;
    std::uintmax_t fileSize = std::filesystem::file_size(fileName, ec);
    if (ec)
        return -1;

    // Allocate buffer to hold file
    char *buf = new char[fileSize];
    if (!buf)
        return -1;
    // Read file
    std::ifstream fin(fileName, std::ios::binary);
    fin.read(buf, fileSize);
    auto failed = !fin;
    fin.close();
    if (failed)
        return -2;
    int r = load(dst, buf, fileSize);
    free(buf);
    return r;
}

void sRgb82TsplBitmap(
    ImageData &dstMonochrome,
    const ImageData &srcSRgb8
) {
    dstMonochrome.width = srcSRgb8.width;
    dstMonochrome.height = srcSRgb8.height;
    dstMonochrome.bytesPerPixel = 1;
    uint32_t widthBytes = (dstMonochrome.width + 7) / 8;
    size_t bitmapBytes = (size_t) widthBytes * dstMonochrome.height;
    dstMonochrome.buffer = (void*) malloc(bitmapBytes);
    memset(dstMonochrome.buffer, 0xff, bitmapBytes);

    switch (srcSRgb8.bytesPerPixel) {
        case 1: {
            // grayscale 8 bits. 1,2,4,8,18
            uint8_t *s = ((uint8_t *) srcSRgb8.buffer);
            for (int y = 0; y < dstMonochrome.height; y++) {
                for (int x = 0; x < dstMonochrome.width; x++) {
                    uint8_t gray = *s;
                    if (gray < 128) {
                        int byteIndex = y * (int) widthBytes + (x / 8);
                        int bitPosition = 7 - (x % 8);
                        ((uint8_t *) dstMonochrome.buffer)[byteIndex] &= ~(1 << bitPosition);
                    }
                    s++;
                }
            }
        }
        break;
        case 3: {
            // RGB
            Rgb8 *s = ((Rgb8 *) srcSRgb8.buffer);
            for (int y = 0; y < dstMonochrome.height; y++) {
                for (int x = 0; x < dstMonochrome.width; x++) {
                    auto gray = (uint8_t) ((54 * s->r + 183 * s->g + 19 * s->b) >> 8);
                    if (gray < 128) {
                        int byteIndex = y * (int) widthBytes + (x / 8);
                        int bitPosition = 7 - (x % 8);
                        ((uint8_t *) dstMonochrome.buffer)[byteIndex] &= ~(1 << bitPosition);
                    }
                    s++;
                }
            }
        }
            break;
        case 4: {
            SRgb8 *s = ((SRgb8 *) srcSRgb8.buffer);
            for (int y = 0; y < dstMonochrome.height; y++) {
                for (int x = 0; x < dstMonochrome.width; x++) {
                    auto gray = (uint8_t) ((54 * s->r + 183 * s->g + 19 * s->b) >> 8);
                    uint8_t alpha = s->s;
                    gray = (uint8_t) ((gray * alpha + 255 * (255 - alpha)) / 255);
                    if (gray < 128) {
                        int byteIndex = y * (int) widthBytes + (x / 8);
                        int bitPosition = 7 - (x % 8);
                        ((uint8_t *) dstMonochrome.buffer)[byteIndex] &= ~(1 << bitPosition);
                    }
                    s++;
                }
            }
        }
        default:
            break;
    }
}
