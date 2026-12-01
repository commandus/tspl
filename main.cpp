/**
 *  -v -p "P1" ../tests/favicon-32x32.png
 */
#include <iostream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include "tspl.h"

#ifdef TARGET_LINUX
#include <libusb-1.0/libusb.h>
#endif

#define _(String) (String)

#include "argtable3/argtable3.h"
#include "image-loader.h"
#include "tspl-image-from-file.h"

#define ERR_CODE_COMMAND_LINE (-1)

int main(int argc, char **argv) {
    CTX *ctx = nullptr;
#ifdef TARGET_LINUX
    if (libusb_init(&ctx) < 0) {
        std::cerr << "libusb error" << std::endl;
        return -1;
    }
    libusb_set_option(ctx, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_ERROR);
#endif

    struct arg_str *a_printer_filter = arg_strn("p", "printer", _("<printer name>"), 0, 1, _("Printer name"));
    struct arg_file *a_file_name = arg_file0(nullptr, nullptr, _("<PNG file name>"), _("PNG image file name"));
    struct arg_str *a_size = arg_str0("s", "size", _("<WxH >"), _("width x height in mm. Default 40x30"));
    struct arg_int *a_gap = arg_int0("g", "gap", _("<height >"), _("gap height in mm. Default 2."));
    struct arg_str *a_str = arg_strn("t", "text", _("<text>"), 0, 100, _("Text line to print"));
    struct arg_lit *a_verbose = arg_litn("v", "verbose", 0, 1, _("-v verbose"));
    struct arg_lit *a_help = arg_lit0("h", "help", _("Show this help"));
    struct arg_end *a_end = arg_end(20);

    void* argtable[] = {
        a_printer_filter, a_file_name, a_str,
        a_size, a_gap,
        a_verbose, a_help, a_end
    };

    // verify the argtable[] entries were allocated successfully
    if (arg_nullcheck(argtable) != 0) {
        arg_freetable(argtable, sizeof(argtable) / sizeof(argtable[0]));
        return ERR_CODE_COMMAND_LINE;
    }
    // Parse the command line as defined by argtable[]
    int errorCount = arg_parse(argc, argv, argtable);

    std::vector<std::string> printerNameFilter;
    for (int i = 0; i < a_printer_filter->count; i++) {
        printerNameFilter.emplace_back(a_printer_filter->sval[i]);
    }

    int gap = 2;
    if (a_gap->count)
        gap = *a_gap->ival;
    int width = 40;
    int height = 30;
    if (a_size->count) {
        std::istringstream ss(*a_size->sval);
        char sep = 0;
        if (!(ss >> width >> sep >> height && sep == 'x'))
            errorCount++;
    }

    std::string fileName;
    if (a_file_name->count)
        fileName = *a_file_name->filename;
    std::vector<std::string> lines;
    for (int i = 0; i < a_str->count; i++) {
        lines.emplace_back(a_str->sval[i]);
    }
    int verbose = a_verbose->count;

    if (errorCount)
        return ERR_CODE_COMMAND_LINE;

    std::vector<UsbPrinterName> printerNames;
    if (findUsbPrinters(ctx, printerNames) <= 0) {
        std::cerr << _("Printer not found") << std::endl;
        exit(0);
    }
    std::vector<UsbPrinter> printers;
    if (printerNameFilter.empty()) {
        for (auto &n : printerNames)
            printers.emplace_back(ctx, n);
    } else {
        for (auto &n : printerNames) {
            for (auto &f : printerNameFilter) {
                if (n == f) {
                    printers.emplace_back(UsbPrinter(ctx, n));
                }
            }
        }
    }

    if (verbose > 0) {
        // print found printer names
        for (auto printer = printers.begin(); printer != printers.end(); printer++) {
            std::cout << printer->name.name << "\t" << printer->name.path << "\t" << std::hex
                      << std::setfill('0') << std::setw(4) << printer->name.vid << ":" << printer->name.pid;
            std::cout << std::endl;
            printer->open();
            if (printer->properties.dpi) {
                std::cout << "\t" << printer->properties.model
                          << "\t S/N " << printer->properties.serialNumber
                          << "\t v. " << printer->properties.versionNumber
                          << "\t " << (int) printer->properties.dpi << "dpi"
                          << "\t " << (int) printer->properties.width << "x" << (int) printer->properties.height
                          << std::endl;
            }
            printer->close();
        }
    }
    if (printers.empty()) {
        std::cerr << _("Printer not found") << std::endl;
        exit(0);
    }
    const std::string tsplPrefix = "SIZE " + std::to_string(width) + " mm, "
        + std::to_string(height) + " mm\r\n"
        "GAP " + std::to_string(gap) + " mm, 0\r\n"
        "CLS\r\n";
    const std::string tsplSuffix = "PRINT 1,1\r\n";

    if (!lines.empty()) {
        for (auto &p : printers) {
            p.open();
            p.write(tsplPrefix);
            int i = 1;
            for(auto &l : lines) {
                std::string line = "TEXT 50," + std::to_string(i * 50) + ",\"ROMAN.TTF\",0,1,1,\"" + escapeQuotes(l) + "\"\r\n";
                p.write(line);
                i++;
            }
            p.write(tsplSuffix);
            p.close();
        }
    }
    if (!fileName.empty()) {
        for (auto &p : printers) {
            ImageData* img = tsplImageFromFile(fileName.c_str());
            if (!img) {
                std::cerr << _("Error loading image from file ") << fileName << std::endl;
                continue;
            }
            p.open();
            p.write(tsplPrefix);
            std::string line = "BITMAP 20,20,"
                + std::to_string(img->widthInBytes()) + ","
                + std::to_string(img->height) + ",0,"
                + std::string((char*) img->buffer, img->size())
                + "\r\n";
            p.write(line);
            p.write(tsplSuffix);
            p.close();
            delete img;
        }
    }
#ifdef TARGET_LINUX
    libusb_exit(ctx);
#endif
    return 0;
}
