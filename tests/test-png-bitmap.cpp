#include <iostream>
#include <iomanip>
#include "image-loader.h"
#include "tspl-image-from-file.h"

/**
 * test-png-bitmap
 */
int main(
    int argc,
    char *argv[]
)
{
    const char* fileName = "../../tests/favicon-32x32.png";
    // const char* fileName = "../../tests/favicon-72x72.png";
    // const char* fileName = "../../tests/favicon-192x192.png";
    ImageData* img = tsplImageFromFile(fileName);
    if (!img) {
        std::cerr << "File " << fileName << " not found" << std::endl;
        return -1;
    }

    std::cout << img->width << "x" << img->height
        << " bytes per pixel " << (int) img->bytesPerPixel
        << " size = " << img->size() << std::endl;
    int px = 0;
    for (int y = 0; y < img->height; y++) {
        for (int x = 0; x < img->widthInBytes(); x++) {
            int c = (int)((uint8_t*) img->buffer)[px];
            if (c == 0xff)
                std::cout << "__";
            else
                std::cout << std::setfill('0') << std::setw(2) << std::hex << c;
            px++;
        }
        std::cout << std::endl;
    }
    delete img;
    return 0;
}
