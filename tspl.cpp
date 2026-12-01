#include "tspl.h"
#include <algorithm>
#include <iostream>
#include <sstream>
#include <csignal>

#ifdef TARGET_WINDOWS
#include <regex>
#include <setupapi.h>
#include <initguid.h>
#include <hidsdi.h>
DEFINE_GUID(GUID_DEVINTERFACE_USBPRINT, 0x28d78fad, 0x5a12, 0x11D1, 0xae, 0x5b, 0x00, 0x00, 0xf8, 0x03, 0xa8, 0xc2);
#else
#include <vector>
#include <libusb-1.0/libusb.h>
#endif

enum TSPL_COMMAND {
    CMD_GETSETTING = 0,
    CMD_SYSTEM = 1,
    CMD_INFORMATION = 2,
    CMD_MODEL = 3,
    CMD_DPI = 4,
    CMD_SERIAL = 5,
    CMD_VERSION = 6
};

const char* TSPL_COMMAND_TEXT[] {
    "GETSETTING$",
    "SYSTEM",
    "INFORMATION",
    "MODEL",
    "DPI",
    "SERIAL",
    "VERSION"
};

std::string cmdString(TSPL_COMMAND cmd) {
    std::stringstream ss;
    switch (cmd) {
        case CMD_MODEL:
        case CMD_DPI:
        case CMD_SERIAL:
        case CMD_VERSION:
            ss << TSPL_COMMAND_TEXT[CMD_GETSETTING] << "(\""
                << TSPL_COMMAND_TEXT[CMD_SYSTEM] << "\",\""
                << TSPL_COMMAND_TEXT[CMD_INFORMATION] << "\",\""
                << TSPL_COMMAND_TEXT[cmd] << "\")";
            break;
        default:
            break;
    }
    ss << "\r\n";
    return ss.str();
}

#ifdef TARGET_LINUX

// IEEE 1284 Device ID for USB Printer Class
std::string getIeee1284DeviceId(libusb_device_handle* handle, int interface_num) {
    if (!handle)
        return "";
    std::vector<uint8_t> buffer(1024, 0);
    // Printer Class: wIndex,  alt_setting
    int alt_setting = 0;
    uint16_t wIndex = static_cast<uint16_t>((interface_num << 8) | (alt_setting & 0xFF));

    int len = libusb_control_transfer(
            handle,
            0xa1,   // Device-to-Host | Class | Interface
            0x00,      // GET_DEVICE_ID
            0,          // config index
            wIndex,
            buffer.data(),
            static_cast<uint16_t>(buffer.size()),
            1000
    );

    if (len <= 2)
        return "";

    // big-endian 2 bytes long length
    uint16_t total_len = (static_cast<uint16_t>(buffer.at(0)) << 8) | buffer.at(1);

    size_t actual_len = static_cast<size_t>(len);
    size_t str_len = (total_len >= 2 && total_len <= actual_len) ? (total_len - 2) : (actual_len - 2);
    std::string id(reinterpret_cast<char*>(buffer.data() + 2), str_len);
    while (!id.empty() && id.back() == '\0') {
        id.pop_back();
    }
    return id;
}

// Get string descriptors such Manufacturer, Product
std::string getStringDescriptor(libusb_device_handle* handle, uint8_t desc_index) {
    if (!handle || desc_index == 0)
        return "";
    // USB string descriptor max length is 255 bytes
    std::vector<unsigned char> buffer(256, 0);

    int len = libusb_get_string_descriptor_ascii(
            handle,
            desc_index,
            buffer.data(),
            static_cast<int>(buffer.size())
    );

    if (len <= 0)
        return "";
    std::string result(reinterpret_cast<char*>(buffer.data()), static_cast<size_t>(len));
    return trimSpaces(result);
}

bool isTsplPrinterByDescriptors(
    libusb_device* dev,
    const libusb_device_descriptor& desc,
    int interface_num
) {
    libusb_device_handle* handle = nullptr;
    if (libusb_open(dev, &handle) != 0)
        return false;

    std::string manufacturer = toUpper(getStringDescriptor(handle, desc.iManufacturer));
    std::string product = toUpper(getStringDescriptor(handle, desc.iProduct));
    std::string deviceId = toUpper(getIeee1284DeviceId(handle, interface_num));

    libusb_close(handle);

    // 1. Check CMD in the IEEE 1284
    if (deviceId.find("CMD:TSPL") != std::string::npos ||
        deviceId.find("TSPL2") != std::string::npos) {
        return true;
    }

    // 2. Check TSPL printer brand name
    const std::vector<std::string> knownBrands = {
        "TSC", "XPRINTER", "GODEX", "GAINSCHA", "G-PRINTER", "HPRT", "ATOL", "MERTECH"
    };

    for (const auto& brand : knownBrands) {
        if (manufacturer.find(brand) != std::string::npos
            || product.find(brand) != std::string::npos
            || deviceId.find(brand) != std::string::npos)
            return true;
    }
    return false;
}



/**
 * Find IN, OUT endpoints
 * @param dev USB device
 * @param ep_in return IN endpoint if found
 * @param ep_out return OUT endpoint if found
 * @param interface_num return USB interface number
 * @return true if found
 */
bool findPrinterEndpoints(
    libusb_device* dev,
    uint8_t& ep_in,
    uint8_t& ep_out,
    int& interface_num
) {
    libusb_config_descriptor* config = nullptr;
    // get device configuration
    if (libusb_get_active_config_descriptor(dev, &config) != 0)
        return false;

    bool found = false;
    for (int i = 0; i < config->bNumInterfaces; ++i) {
        const libusb_interface& iface = config->interface[i];
        for (int j = 0; j < iface.num_altsetting; ++j) {
            const libusb_interface_descriptor& desc = iface.altsetting[j];

            // Check printer class (0x07)
            if (desc.bInterfaceClass == LIBUSB_CLASS_PRINTER) {
                interface_num = desc.bInterfaceNumber;
                ep_in = 0;
                ep_out = 0;

                for (int k = 0; k < desc.bNumEndpoints; ++k) {
                    const libusb_endpoint_descriptor& ep = desc.endpoint[k];
                    if ((ep.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK) {
                        if (ep.bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) {
                            ep_in = ep.bEndpointAddress;
                        } else {
                            ep_out = ep.bEndpointAddress;
                        }
                    }
                }
                if (ep_in != 0 && ep_out != 0) {
                    found = true;
                    break;
                }
            }
        }
        if (found)
            break;
    }
    libusb_free_config_descriptor(config);
    return found;
}




int findUsbPrinters(
    CTX *ctx,
    std::vector<UsbPrinterName> &retVal
)
{
    libusb_device** devs = nullptr;
    ssize_t cnt = libusb_get_device_list(ctx, &devs);
    if (cnt < 0)
        return 0;

    for (ssize_t i = 0; i < cnt; ++i) {
        libusb_device* dev = devs[i];
        libusb_device_descriptor desc;
        if (libusb_get_device_descriptor(dev, &desc) != 0)
            continue;

        uint8_t ep_in = 0;
        uint8_t ep_out = 0;
        int interface_num = 0;

        if (findPrinterEndpoints(dev, ep_in, ep_out, interface_num)) {
            libusb_device_handle* handle = nullptr;
            if (libusb_open(dev, &handle) == 0) {
                // Turn off kernel driver if attached
                bool kernel_driver_detached = false;
                if (libusb_kernel_driver_active(handle, interface_num) == 1) {
                    if (libusb_detach_kernel_driver(handle, interface_num) == 0) {
                        kernel_driver_detached = true;
                    }
                }

                if (libusb_claim_interface(handle, interface_num) == 0) {
                    // FOUND
                    libusb_config_descriptor* config = nullptr;
                    // get device descriptor
                    libusb_device_descriptor desc {};
                    if (libusb_get_device_descriptor(devs[i], &desc) == 0) {
                        std::string name = getStringDescriptor(handle, desc.iProduct);
                        retVal.emplace_back(desc.idVendor, desc.idProduct, name, "");
                    }
                    libusb_release_interface(handle, interface_num);
                }

                if (kernel_driver_detached) {
                    libusb_attach_kernel_driver(handle, interface_num);
                }
                libusb_close(handle);
            }
        }
    }
    libusb_free_device_list(devs, 1);
    // retVal.emplace_back(0x0483, 0x5720,"", "P1");
    return retVal.size();
}
#endif

#ifdef TARGET_WINDOWS
int findUsbPrinters(
    [[maybe_unused]] CTX *ctx,
    std::vector<UsbPrinterName> &retVal
)
{
    HDEVINFO hDevInfo = SetupDiGetClassDevsA(&GUID_DEVINTERFACE_USBPRINT, nullptr, nullptr, DIGCF_DEVICEINTERFACE | DIGCF_PRESENT);
    if (hDevInfo == INVALID_HANDLE_VALUE)
        return -1;

    SP_DEVICE_INTERFACE_DATA interfaceData;
    interfaceData.cbSize = sizeof(SP_DEVICE_INTERFACE_DATA);

    int c = 0;
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(hDevInfo, nullptr, &GUID_DEVINTERFACE_USBPRINT, i, &interfaceData); ++i) {
        // Get buffer size
        DWORD detailSize = 0;
        SetupDiGetDeviceInterfaceDetailA(hDevInfo, &interfaceData, nullptr, 0, &detailSize, nullptr);

        auto detailData = (PSP_DEVICE_INTERFACE_DETAIL_DATA_A) malloc (detailSize);
        detailData->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_A);

        // Get path
        if (SetupDiGetDeviceInterfaceDetailA(hDevInfo, &interfaceData, detailData, detailSize, nullptr, nullptr)) {
            std::string path(detailData->DevicePath);

            std::string pathUpper = toUpper(path);

            // Check path must looks like:
            // \\?\USB#VID_0483&PID_5720#USB001#{28D78FAD-5A12-11D1-AE5B-0000F803A8C2}
            //
            std::regex reg("VID_([0-9A-Fa-f]{4})&PID_([0-9A-Fa-f]{4})#(.*)#");
            std::smatch matches;

            if (std::regex_search(pathUpper, matches, reg)) {
                SP_DEVINFO_DATA devInfoData;
                devInfoData.cbSize = sizeof(SP_DEVINFO_DATA);
                SetupDiGetDeviceInterfaceDetailA(hDevInfo, &interfaceData, nullptr, 0, &detailSize, &devInfoData);

                DWORD propertyRegDataType = 0;
                char friendlyName[256] = {0};
                if (SetupDiGetDeviceRegistryPropertyA(hDevInfo, &devInfoData, SPDRP_FRIENDLYNAME,
                    &propertyRegDataType, (PBYTE) friendlyName, sizeof(friendlyName), nullptr)) {
                }

                retVal.emplace_back(
                (uint16_t) std::stoul(matches[1].str(), nullptr, 16),
                (uint16_t) std::stoul(matches[2].str(), nullptr, 16),
                path, trimSpaces(friendlyName)
                );
                c++;
            }
        }
        free(detailData);
    }
    SetupDiDestroyDeviceInfoList(hDevInfo);
    return c;
}

#endif

UsbPrinterName::UsbPrinterName()
    : vid(0), pid(0)
{

}

UsbPrinterName::UsbPrinterName(
    uint16_t aVid,
    uint16_t aPid
)
    : vid(aVid), pid(aPid)
{

}

UsbPrinterName::UsbPrinterName(
    uint16_t aVid,
    uint16_t aPid,
    const std::string &aPath
)
    : vid(aVid), pid(aPid), path(aPath)
{

}

UsbPrinterName::UsbPrinterName(
    uint16_t aVid,
    uint16_t aPid,
    const std::string &aPath,
    const std::string &aName
)
    : vid(aVid), pid(aPid), path(aPath), name(aName)
{

}

UsbPrinterName::UsbPrinterName(
    const UsbPrinterName &name
)
    : vid(name.vid), pid(name.pid), path(name.path), name(name.name)
{
}

bool UsbPrinterName::operator==(
    const std::string &cmpName
) const {
    return toUpper(cmpName) == toUpper(name);
}

UsbPrinter::UsbPrinter(
    CTX *aCtx,
    const UsbPrinterName &aName
)
    : ctx(aCtx), name(aName)
{
#ifdef TARGET_WINDOWS
    deviceHandle = INVALID_HANDLE_VALUE;
#endif
#ifdef TARGET_LINUX
    deviceHandle = 0;
#endif
}

int UsbPrinter::open()
{
#ifdef TARGET_WINDOWS
    if (deviceHandle != INVALID_HANDLE_VALUE)
        return 0; // already opened
    deviceHandle = CreateFileA(
            name.path.c_str(),
            GENERIC_READ | GENERIC_WRITE,
            FILE_SHARE_READ | FILE_SHARE_WRITE,
            nullptr,
            OPEN_EXISTING,
            FILE_FLAG_OVERLAPPED,
            nullptr
    );
    if (deviceHandle == INVALID_HANDLE_VALUE)
        return -1;
#endif
#ifdef TARGET_LINUX
    if (deviceHandle)
        return 0; // already opened
    deviceHandle = libusb_open_device_with_vid_pid(ctx, name.vid, name.pid);
    if (!deviceHandle)
        return -1;
    interfaceNumber = 0;
    if (libusb_kernel_driver_active(deviceHandle, interfaceNumber) == 1) {
        std::cout << _("Kernel driver activated. Trying to deactivate driver..") << std::endl;
        int deactivateErrorCode = libusb_detach_kernel_driver(deviceHandle, interfaceNumber);
        if (deactivateErrorCode == 0) {
            std::cout << _("Kernel driver deactivated successfully.") << std::endl;
        } else {
            std::cerr << _("Kernel driver deactivation error ") << deactivateErrorCode << std::endl;
            return deactivateErrorCode;
        }
    }

    int r = libusb_claim_interface(deviceHandle, interfaceNumber);
    if (r < 0) {
        std::cerr << _("Claim interface error (") << r << ")." << std::endl;
        return -1;
    }

#endif
    if (readProperties() != 0) {
        readUsbName(name.name);
    }
    return 0;
}

void UsbPrinter::close() {
#ifdef TARGET_WINDOWS
    if (deviceHandle != INVALID_HANDLE_VALUE) {
        CloseHandle(deviceHandle);
        deviceHandle = INVALID_HANDLE_VALUE;
    }
#endif
#ifdef TARGET_LINUX
    if (deviceHandle) {
        libusb_release_interface(deviceHandle, interfaceNumber);
        libusb_attach_kernel_driver(deviceHandle, interfaceNumber);
        libusb_close(deviceHandle);
    }
#endif
}

int UsbPrinter::query(
    std::string& retVal,
    const std::string& request
) {
    int r = write(request);
    if (r)
        return r;
    delay();
    r = read(retVal);
    return r;
}

int UsbPrinter::readProperties() {
    std::string status;
    int r = query(properties.model, cmdString(CMD_MODEL));
    if (r)
        return r;
    std::string s;
    r = query(s, cmdString(CMD_DPI));
    if (r)
        return r;
    properties.dpi = strtol(s.c_str(), nullptr, 10);
    r = query(properties.serialNumber, cmdString(CMD_SERIAL));
    if (r)
        return r;
    r = query(properties.versionNumber, cmdString(CMD_VERSION));
    return r;
}

int UsbPrinter::write(
    const void* buffer,
    size_t len
) const
{
#ifdef TARGET_WINDOWS
    DWORD bytesWritten;
    OVERLAPPED overlapped = { 0 };
    overlapped.hEvent = CreateEvent(nullptr, TRUE, FALSE, nullptr); // Manual-reset event
    if (overlapped.hEvent == nullptr) {
        return -2;
    }
    int r = 0;
    if (!WriteFile(deviceHandle, buffer, (DWORD) len, &bytesWritten, &overlapped)) {
        DWORD waitResult = WaitForSingleObject(overlapped.hEvent, 10000);
        if (waitResult == WAIT_OBJECT_0) {
            if (GetOverlappedResult(deviceHandle, &overlapped, &bytesWritten, TRUE)) {
                // data received with delay
            } else {
                // error
                r = -3;
            }
        } else if (waitResult == WAIT_TIMEOUT) {
            CancelIoEx(deviceHandle, &overlapped);
            r = -4;
        } else
            r = -5;
    }
    return r;
#endif
#ifdef TARGET_LINUX
    int actual_length = 0;
    unsigned int timeout_ms = 5000;
    uint8_t endpoint_out = 1;
    int r = libusb_bulk_transfer(deviceHandle, endpoint_out, (unsigned char *) buffer, len, &actual_length, timeout_ms);
    return r;
#endif

}

int UsbPrinter::write(
    const std::string &value
)
{
    return write(value.c_str(), value.size());
}

void UsbPrinter::delay() {
#ifdef TARGET_WINDOWS
    Sleep(200);
#endif
#ifdef TARGET_LINUX
    sleep(1);
#endif
}

int UsbPrinter::read(
    std::string &retVal
) {
    char receivedData[1024]; // 64, 512 or 1024
#ifdef TARGET_WINDOWS
    DWORD bytesRead = 0;
    int r = 0;
    OVERLAPPED overlapped = { 0 };

    overlapped.hEvent = CreateEvent(nullptr, TRUE, FALSE, nullptr); // Manual-reset event
    if (overlapped.hEvent == nullptr)
        return -2;

    if (ReadFile(deviceHandle, receivedData, (DWORD) (sizeof receivedData), &bytesRead, &overlapped)) {
        GetOverlappedResult(deviceHandle, &overlapped, &bytesRead, FALSE);
    } else {
        DWORD err = GetLastError();
        if (err == ERROR_IO_PENDING) {
            DWORD waitResult = WaitForSingleObject(overlapped.hEvent, 1000);
            if (waitResult == WAIT_OBJECT_0) {
                if (!GetOverlappedResult(deviceHandle, &overlapped, &bytesRead, FALSE)) {
                    r = -3;
                }
            } else {
                CancelIoEx(deviceHandle, &overlapped);
                // Wait for the driver to finish aborting before stack variables are destroyed
                GetOverlappedResult(deviceHandle, &overlapped, &bytesRead, TRUE);
                r = -4;
            }
        } else
            r = -5;
    }
    CloseHandle(overlapped.hEvent);
#endif
#ifdef TARGET_LINUX
    int bytesRead = 0;
    int r = libusb_bulk_transfer(deviceHandle, 0x81, (unsigned char *) receivedData, sizeof(receivedData), &bytesRead, 1000); // 1s
#endif

    if (r == 0 && bytesRead > 0)
        retVal = std::string(receivedData, bytesRead);
    return r;
}

UsbPrinter::UsbPrinter(
    const UsbPrinter &value
)
    : ctx(value.ctx), name(value.name), properties(value.properties), deviceHandle(value.deviceHandle)
{
}

UsbPrinter::~UsbPrinter() {
}

#ifdef TARGET_WINDOWS
static std::string wcharToUtf8(
    const wchar_t* src
)
{
    if (!src)
        return {};
    int sizeNeeded = WideCharToMultiByte(CP_UTF8, 0, src, -1, nullptr, 0, nullptr, nullptr);
    if (sizeNeeded <= 0)
        return "";
    std::string r(sizeNeeded - 1, 0); // zero terminated
    WideCharToMultiByte(CP_UTF8, 0, src, -1, &r[0], sizeNeeded, nullptr, nullptr);
    return r;
}
#endif

int UsbPrinter::readUsbName(
    std::string &retVal
) {
#ifdef TARGET_WINDOWS
    WCHAR productString[128] = { 0 };
    if (!HidD_GetProductString(deviceHandle, productString, sizeof(productString)))
        return -1;
    retVal = wcharToUtf8(productString);
#endif
    return 0;
}

UsbPrinterProperties::UsbPrinterProperties()
    : dpi(0), width(0), height(0)
{

}

UsbPrinterProperties::UsbPrinterProperties(
    const UsbPrinterProperties &value
)
    : model(value.model), serialNumber(value.serialNumber), versionNumber(value.versionNumber),
    dpi(value.dpi), width(value.width), height(value.height)
{

}

std::string escapeQuotes(
    const std::string &s
) {
    std::string r;
    r.reserve(s.size() + 8);
    for (char c : s) {
        if (c == '"')
            r += R"(\")";
        else
            r += c;
    }
    return r;
}

std::string trimSpaces(
    const std::string &s
) {
    const std::string_view whitespace = " \t\n\r\f\v";
    const size_t start = s.find_first_not_of(whitespace);
    if (start == std::string_view::npos)
        return {};

    const size_t end = s.find_last_not_of(whitespace);
    return s.substr(start, end - start + 1);
}

std::string toUpper(
    std::string s
) {
    std::transform(s.begin(), s.end(), s.begin(),
    [](unsigned char c) { return std::toupper(c); });
    return s;
}
