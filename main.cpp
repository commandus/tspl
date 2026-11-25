#include <iostream>
#include <iomanip>
#include "tspl.h"

#ifdef TARGET_LINUX
#include <libusb-1.0/libusb.h>
#endif

int main(int argc, char **argv) {
    CTX *ctx = nullptr;
#ifdef TARGET_LINUX
    if (libusb_init(&ctx) < 0) {
        std::cerr << "libusb error" << std::endl;
        return -1;
    }
    libusb_set_option(ctx, LIBUSB_OPTION_LOG_LEVEL, LIBUSB_LOG_LEVEL_ERROR);
#endif
    std::string tsplPrefix =
        "SIZE 40 mm, 30 mm\r\n"
        "GAP 2 mm, 0\r\n"
        "CLS\r\n"
        "TEXT 50,50,\"ROMAN.TTF\",0,1,1,\"";
    std::string tsplSuffix =
        "\"\r\n"
        "PRINT 1,1\r\n";

    std::vector<UsbPrinterName> printerNames;
    if (findUsbPrinters(ctx, printerNames) > 0) {
        for (auto printerName = printerNames.begin(); printerName != printerNames.end(); printerName++) {
            std::cout << printerName->name << "\t" << printerName->path << "\t" << std::hex
                      << std::setfill('0') << std::setw(4) << printerName->vid << ":" << printerName->pid;
            std::cout << std::endl;
            UsbPrinter printer(ctx, *printerName);
            // printer.readProperties();
            std::cout << "\t" << printer.properties.model
                << "\t S/N " << printer.properties.serialNumber
                << "\t v. " << printer.properties.versionNumber
                << "\t " << (int) printer.properties.dpi << "dpi"
                << "\t " << (int) printer.properties.width << "x" << (int) printer.properties.height
                << std::endl;
            if (argc > 1) {
                int r = printer.write(tsplPrefix + argv[1] + tsplSuffix);
                if (r)
                    std::cerr << "Error print " << r << std::endl;
            }
        }
    }
#ifdef TARGET_LINUX
    libusb_exit(ctx);
#endif
    return 0;
}
