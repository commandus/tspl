#include "png-loader.h"
#include "wpng/wpng_read.h"

int32_t PngLoader::load(
    ImageData *dst,
    void *srcPng,
    size_t srcPngSize
) {
    byte_buffer inBuffer = {(uint8_t *) srcPng, srcPngSize, srcPngSize, 0 };
    wpng_load_output output;
    memset(&output, 0, sizeof(wpng_load_output));
    uint32_t flags = WPNG_READ_FORCE_8BIT;
    wpng_load(&inBuffer, flags, &output);
    if (output.error)
        return -2;
    if (dst) {
        dst->buffer = (void*) output.data;
        dst->width = output.width;
        dst->height = output.height;
        dst->bytesPerPixel = output.bytes_per_pixel;
        dst->is16bits = output.is_16bit != 0;
    }
    return (int32_t) output.size;
}
