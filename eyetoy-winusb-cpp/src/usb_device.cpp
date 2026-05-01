#include "eyetoy/usb_device.hpp"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

#include "eyetoy/logging.hpp"

namespace eyetoy {

namespace {

std::string libusbErrorName(int code) {
    return std::string(libusb_error_name(code));
}

std::string descriptorBytes(const unsigned char* extra, int length) {
    if (extra == nullptr || length <= 0) {
        return {};
    }
    return bytesToHex(extra, static_cast<size_t>(length), 256);
}

std::string endpointTransferType(uint8_t attributes) {
    switch (attributes & LIBUSB_TRANSFER_TYPE_MASK) {
    case LIBUSB_TRANSFER_TYPE_CONTROL:
        return "control";
    case LIBUSB_TRANSFER_TYPE_ISOCHRONOUS:
        return "isochronous";
    case LIBUSB_TRANSFER_TYPE_BULK:
        return "bulk";
    case LIBUSB_TRANSFER_TYPE_INTERRUPT:
        return "interrupt";
    default:
        return "unknown";
    }
}

bool isInputEndpoint(uint8_t endpointAddress) {
    return (endpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN;
}

} // namespace

UsbError::UsbError(const std::string& operation, int code)
    : std::runtime_error(operation + " failed: " + libusbErrorName(code)),
      code_(code) {}

UsbContext::UsbContext(bool enableLibusbDebug) {
    const int ret = libusb_init(&context_);
    if (ret != LIBUSB_SUCCESS) {
        throw UsbError("libusb_init", ret);
    }

    if (enableLibusbDebug) {
        libusb_set_option(context_, LIBUSB_OPTION_LOG_LEVEL,
                          LIBUSB_LOG_LEVEL_DEBUG);
    }
}

UsbContext::~UsbContext() {
    if (context_ != nullptr) {
        libusb_exit(context_);
    }
}

UsbDevice::UsbDevice(UsbContext& context, libusb_device_handle* handle)
    : context_(context), handle_(handle) {}

UsbDevice::~UsbDevice() {
    close();
}

UsbDevice::UsbDevice(UsbDevice&& other) noexcept
    : context_(other.context_),
      handle_(other.handle_),
      claimedInterfaces_(std::move(other.claimedInterfaces_)) {
    other.handle_ = nullptr;
    other.claimedInterfaces_.clear();
}

libusb_device* UsbDevice::device() const noexcept {
    return handle_ == nullptr ? nullptr : libusb_get_device(handle_);
}

std::vector<UsbDeviceSummary> UsbDevice::enumerate(UsbContext& context) {
    libusb_device** devices = nullptr;
    const ssize_t count = libusb_get_device_list(context.get(), &devices);
    if (count < 0) {
        throw UsbError("libusb_get_device_list", static_cast<int>(count));
    }

    std::vector<UsbDeviceSummary> results;
    results.reserve(static_cast<size_t>(count));

    for (ssize_t i = 0; i < count; ++i) {
        libusb_device_descriptor desc{};
        const int ret = libusb_get_device_descriptor(devices[i], &desc);
        if (ret != LIBUSB_SUCCESS) {
            log(LogLevel::Warning,
                "libusb_get_device_descriptor failed while enumerating: " +
                    libusbErrorName(ret));
            continue;
        }

        results.push_back(UsbDeviceSummary{
            libusb_get_bus_number(devices[i]),
            libusb_get_device_address(devices[i]),
            desc.idVendor,
            desc.idProduct,
            desc.bDeviceClass,
            desc.bDeviceSubClass,
            desc.bDeviceProtocol,
            desc.bNumConfigurations,
        });
    }

    libusb_free_device_list(devices, 1);
    return results;
}

std::unique_ptr<UsbDevice> UsbDevice::open(UsbContext& context,
                                           uint16_t vendorId,
                                           uint16_t productId) {
    libusb_device** devices = nullptr;
    const ssize_t count = libusb_get_device_list(context.get(), &devices);
    if (count < 0) {
        throw UsbError("libusb_get_device_list", static_cast<int>(count));
    }

    libusb_device_handle* opened = nullptr;
    for (ssize_t i = 0; i < count; ++i) {
        libusb_device_descriptor desc{};
        const int ret = libusb_get_device_descriptor(devices[i], &desc);
        if (ret != LIBUSB_SUCCESS) {
            continue;
        }

        if (desc.idVendor == vendorId && desc.idProduct == productId) {
            const int openRet = libusb_open(devices[i], &opened);
            if (openRet != LIBUSB_SUCCESS) {
                libusb_free_device_list(devices, 1);
                throw UsbError("libusb_open", openRet);
            }
            break;
        }
    }

    libusb_free_device_list(devices, 1);

    if (opened == nullptr) {
        std::ostringstream out;
        out << "USB device " << hexWord(vendorId) << ':' << hexWord(productId)
            << " was not found";
        throw std::runtime_error(out.str());
    }

    return std::make_unique<UsbDevice>(context, opened);
}

std::string UsbDevice::readStringDescriptor(uint8_t index) const {
    if (index == 0 || handle_ == nullptr) {
        return {};
    }

    unsigned char buffer[256] = {};
    const int ret = libusb_get_string_descriptor_ascii(
        handle_, index, buffer, static_cast<int>(sizeof(buffer)));
    if (ret < 0) {
        return {};
    }
    return std::string(reinterpret_cast<char*>(buffer),
                       static_cast<size_t>(ret));
}

void UsbDevice::dumpDescriptors() const {
    libusb_device* dev = device();
    if (dev == nullptr) {
        throw std::runtime_error("Cannot dump descriptors for a closed device");
    }

    libusb_device_descriptor desc{};
    int ret = libusb_get_device_descriptor(dev, &desc);
    if (ret != LIBUSB_SUCCESS) {
        throw UsbError("libusb_get_device_descriptor", ret);
    }

    std::ostringstream out;
    out << "Device descriptor:\n"
        << "  bus/address: " << static_cast<int>(libusb_get_bus_number(dev))
        << '/' << static_cast<int>(libusb_get_device_address(dev)) << '\n'
        << "  bcdUSB: " << hexWord(desc.bcdUSB) << '\n'
        << "  class/subclass/protocol: " << hexByte(desc.bDeviceClass) << '/'
        << hexByte(desc.bDeviceSubClass) << '/' << hexByte(desc.bDeviceProtocol)
        << '\n'
        << "  max packet size ep0: " << static_cast<int>(desc.bMaxPacketSize0)
        << '\n'
        << "  VID:PID: " << hexWord(desc.idVendor) << ':'
        << hexWord(desc.idProduct) << '\n'
        << "  bcdDevice: " << hexWord(desc.bcdDevice) << '\n'
        << "  manufacturer[" << static_cast<int>(desc.iManufacturer)
        << "]: " << readStringDescriptor(desc.iManufacturer) << '\n'
        << "  product[" << static_cast<int>(desc.iProduct)
        << "]: " << readStringDescriptor(desc.iProduct) << '\n'
        << "  serial[" << static_cast<int>(desc.iSerialNumber)
        << "]: " << readStringDescriptor(desc.iSerialNumber) << '\n'
        << "  configurations: " << static_cast<int>(desc.bNumConfigurations);
    log(LogLevel::Info, out.str());

    for (uint8_t configIndex = 0; configIndex < desc.bNumConfigurations;
         ++configIndex) {
        libusb_config_descriptor* config = nullptr;
        ret = libusb_get_config_descriptor(dev, configIndex, &config);
        if (ret != LIBUSB_SUCCESS) {
            log(LogLevel::Warning,
                "libusb_get_config_descriptor(" +
                    std::to_string(configIndex) + ") failed: " +
                    libusbErrorName(ret));
            continue;
        }

        std::ostringstream configOut;
        configOut << "Configuration " << static_cast<int>(configIndex)
                  << ":\n"
                  << "  bConfigurationValue: "
                  << static_cast<int>(config->bConfigurationValue) << '\n'
                  << "  attributes: " << hexByte(config->bmAttributes)
                  << " maxPower: " << static_cast<int>(config->MaxPower * 2)
                  << "mA\n"
                  << "  interfaces: "
                  << static_cast<int>(config->bNumInterfaces) << '\n';
        if (config->extra_length > 0) {
            configOut << "  extra: "
                      << descriptorBytes(config->extra, config->extra_length)
                      << '\n';
        }

        for (uint8_t ifaceIndex = 0; ifaceIndex < config->bNumInterfaces;
             ++ifaceIndex) {
            const libusb_interface& iface = config->interface[ifaceIndex];
            configOut << "  Interface array " << static_cast<int>(ifaceIndex)
                      << " alternate count: " << iface.num_altsetting << '\n';

            for (int altIndex = 0; altIndex < iface.num_altsetting;
                 ++altIndex) {
                const libusb_interface_descriptor& alt =
                    iface.altsetting[altIndex];
                configOut << "    interface "
                          << static_cast<int>(alt.bInterfaceNumber)
                          << " alt " << static_cast<int>(alt.bAlternateSetting)
                          << " class/sub/proto " << hexByte(alt.bInterfaceClass)
                          << '/' << hexByte(alt.bInterfaceSubClass) << '/'
                          << hexByte(alt.bInterfaceProtocol)
                          << " endpoints "
                          << static_cast<int>(alt.bNumEndpoints) << '\n';
                if (alt.extra_length > 0) {
                    configOut << "      extra: "
                              << descriptorBytes(alt.extra, alt.extra_length)
                              << '\n';
                }

                for (uint8_t epIndex = 0; epIndex < alt.bNumEndpoints;
                     ++epIndex) {
                    const libusb_endpoint_descriptor& ep =
                        alt.endpoint[epIndex];
                    configOut << "      endpoint "
                              << hexByte(ep.bEndpointAddress)
                              << " " << endpointTransferType(ep.bmAttributes)
                              << " maxPacket "
                              << ep.wMaxPacketSize
                              << " interval "
                              << static_cast<int>(ep.bInterval) << '\n';
                    if (ep.extra_length > 0) {
                        configOut << "        extra: "
                                  << descriptorBytes(ep.extra,
                                                     ep.extra_length)
                                  << '\n';
                    }
                }
            }
        }

        log(LogLevel::Info, configOut.str());
        libusb_free_config_descriptor(config);
    }
}

std::optional<EndpointInfo> UsbDevice::findEndpoint(
    libusb_device* device,
    int interfaceNumber,
    int alternateSetting,
    uint8_t preferredEndpoint) {
    libusb_config_descriptor* config = nullptr;
    int ret = libusb_get_active_config_descriptor(device, &config);
    if (ret != LIBUSB_SUCCESS) {
        ret = libusb_get_config_descriptor(device, 0, &config);
    }
    if (ret != LIBUSB_SUCCESS) {
        return std::nullopt;
    }

    std::optional<EndpointInfo> selected;

    for (uint8_t ifaceIndex = 0; ifaceIndex < config->bNumInterfaces;
         ++ifaceIndex) {
        const libusb_interface& iface = config->interface[ifaceIndex];
        for (int altIndex = 0; altIndex < iface.num_altsetting; ++altIndex) {
            const libusb_interface_descriptor& alt =
                iface.altsetting[altIndex];
            if (alt.bInterfaceNumber != interfaceNumber) {
                continue;
            }
            if (alternateSetting >= 0 &&
                alt.bAlternateSetting != alternateSetting) {
                continue;
            }

            for (uint8_t epIndex = 0; epIndex < alt.bNumEndpoints; ++epIndex) {
                const libusb_endpoint_descriptor& ep = alt.endpoint[epIndex];
                const bool isIso =
                    (ep.bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) ==
                    LIBUSB_TRANSFER_TYPE_ISOCHRONOUS;
                if (!isIso || !isInputEndpoint(ep.bEndpointAddress)) {
                    continue;
                }

                EndpointInfo candidate{
                    alt.bInterfaceNumber,
                    alt.bAlternateSetting,
                    ep.bEndpointAddress,
                    ep.bmAttributes,
                    ep.wMaxPacketSize,
                    ep.bInterval,
                };

                if (preferredEndpoint != 0 &&
                    ep.bEndpointAddress == preferredEndpoint) {
                    selected = candidate;
                    if (alternateSetting >= 0) {
                        libusb_free_config_descriptor(config);
                        return selected;
                    }
                } else if (!selected ||
                           candidate.maxPacketSize > selected->maxPacketSize) {
                    selected = candidate;
                }
            }
        }
    }

    libusb_free_config_descriptor(config);
    return selected;
}

EndpointInfo UsbDevice::claimInterface(int interfaceNumber,
                                       int alternateSetting,
                                       uint8_t preferredEndpoint) {
    libusb_device* dev = device();
    if (dev == nullptr) {
        throw std::runtime_error("Cannot claim a closed device");
    }

    auto endpoint = findEndpoint(dev, interfaceNumber, alternateSetting,
                                 preferredEndpoint);
    if (!endpoint) {
        std::ostringstream msg;
        msg << "No isochronous IN endpoint found on interface "
            << interfaceNumber << " alt " << alternateSetting;
        throw std::runtime_error(msg.str());
    }

    const int kernelActive = libusb_kernel_driver_active(handle_,
                                                         interfaceNumber);
    if (kernelActive == 1) {
        log(LogLevel::Info,
            "Detaching existing kernel driver from interface " +
                std::to_string(interfaceNumber));
        const int detachRet = libusb_detach_kernel_driver(handle_,
                                                          interfaceNumber);
        if (detachRet != LIBUSB_SUCCESS) {
            throw UsbError("libusb_detach_kernel_driver", detachRet);
        }
    } else if (kernelActive < 0 &&
               kernelActive != LIBUSB_ERROR_NOT_SUPPORTED &&
               kernelActive != LIBUSB_ERROR_NOT_FOUND) {
        log(LogLevel::Debug,
            "libusb_kernel_driver_active returned " +
                libusbErrorName(kernelActive));
    }

    int ret = libusb_claim_interface(handle_, interfaceNumber);
    if (ret != LIBUSB_SUCCESS) {
        throw UsbError("libusb_claim_interface", ret);
    }
    claimedInterfaces_.push_back(interfaceNumber);

    ret = libusb_set_interface_alt_setting(
        handle_, interfaceNumber, endpoint->alternateSetting);
    if (ret != LIBUSB_SUCCESS) {
        throw UsbError("libusb_set_interface_alt_setting", ret);
    }

    std::ostringstream out;
    out << "Claimed interface " << endpoint->interfaceNumber
        << " alt " << endpoint->alternateSetting
        << " endpoint " << hexByte(endpoint->address)
        << " packetSize " << endpoint->maxPacketSize;
    log(LogLevel::Info, out.str());
    return *endpoint;
}

void UsbDevice::releaseInterface(int interfaceNumber) {
    if (handle_ == nullptr) {
        return;
    }

    const int ret = libusb_release_interface(handle_, interfaceNumber);
    if (ret != LIBUSB_SUCCESS) {
        log(LogLevel::Warning,
            "libusb_release_interface(" + std::to_string(interfaceNumber) +
                ") failed: " + libusbErrorName(ret));
    }

    claimedInterfaces_.erase(std::remove(claimedInterfaces_.begin(),
                                         claimedInterfaces_.end(),
                                         interfaceNumber),
                             claimedInterfaces_.end());
}

int UsbDevice::controlTransfer(uint8_t bmRequestType,
                               uint8_t bRequest,
                               uint16_t wValue,
                               uint16_t wIndex,
                               uint8_t* data,
                               uint16_t wLength,
                               unsigned int timeoutMs,
                               const std::string& label) {
    std::ostringstream before;
    before << "USB control " << label
           << " bmRequestType=" << hexByte(bmRequestType)
           << " bRequest=" << hexByte(bRequest)
           << " wValue=" << hexWord(wValue)
           << " wIndex=" << hexWord(wIndex)
           << " wLength=" << wLength;
    if (data != nullptr && wLength > 0 &&
        (bmRequestType & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_OUT) {
        before << " out=[" << bytesToHex(data, wLength, 32) << ']';
    }
    log(LogLevel::Debug, before.str());

    const int ret = libusb_control_transfer(handle_, bmRequestType, bRequest,
                                            wValue, wIndex, data, wLength,
                                            timeoutMs);

    std::ostringstream after;
    after << "USB control complete " << label << " ret=" << ret;
    if (ret >= 0 && data != nullptr && wLength > 0 &&
        (bmRequestType & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_IN) {
        after << " in=[" << bytesToHex(data, static_cast<size_t>(ret), 32)
              << ']';
    } else if (ret < 0) {
        after << " (" << libusbErrorName(ret) << ')';
    }
    log(ret < 0 ? LogLevel::Warning : LogLevel::Debug, after.str());

    if (ret < 0) {
        throw UsbError(label, ret);
    }
    return ret;
}

void UsbDevice::bridgeWrite(uint16_t reg,
                            uint8_t value,
                            unsigned int timeoutMs) {
    uint8_t data = value;
    const int ret = controlTransfer(0x40, 0x01, 0x0000, reg, &data, 1,
                                    timeoutMs,
                                    "OV519 reg_w " + hexWord(reg));
    if (ret != 1) {
        throw std::runtime_error("Short OV519 register write to " +
                                 hexWord(reg));
    }
}

uint8_t UsbDevice::bridgeRead(uint16_t reg, unsigned int timeoutMs) {
    uint8_t data = 0;
    const int ret = controlTransfer(0xc0, 0x01, 0x0000, reg, &data, 1,
                                    timeoutMs,
                                    "OV519 reg_r " + hexWord(reg));
    if (ret != 1) {
        throw std::runtime_error("Short OV519 register read from " +
                                 hexWord(reg));
    }
    return data;
}

void UsbDevice::close() {
    if (handle_ == nullptr) {
        return;
    }

    const auto interfaces = claimedInterfaces_;
    for (int iface : interfaces) {
        releaseInterface(iface);
    }

    libusb_close(handle_);
    handle_ = nullptr;
}

} // namespace eyetoy
