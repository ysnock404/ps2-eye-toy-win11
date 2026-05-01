#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#if __has_include(<libusb.h>)
#include <libusb.h>
#else
#include <libusb-1.0/libusb.h>
#endif

namespace eyetoy {

constexpr uint16_t kSonyVendorId = 0x054c;
constexpr uint16_t kNamtaiVideoProductId = 0x0155;
constexpr uint8_t kDefaultVideoEndpoint = 0x81;
constexpr int kDefaultVideoInterface = 0;
constexpr int kDefaultVideoAlternate = 4;
constexpr int kDefaultIsoPacketSize = 896;

class UsbError : public std::runtime_error {
public:
    UsbError(const std::string& operation, int code);
    int code() const noexcept { return code_; }

private:
    int code_;
};

struct UsbDeviceSummary {
    uint8_t bus = 0;
    uint8_t address = 0;
    uint16_t vendorId = 0;
    uint16_t productId = 0;
    uint8_t deviceClass = 0;
    uint8_t deviceSubClass = 0;
    uint8_t deviceProtocol = 0;
    uint8_t configurationCount = 0;
};

struct EndpointInfo {
    int interfaceNumber = kDefaultVideoInterface;
    int alternateSetting = kDefaultVideoAlternate;
    uint8_t address = kDefaultVideoEndpoint;
    uint8_t attributes = 0;
    uint16_t maxPacketSize = kDefaultIsoPacketSize;
    uint8_t interval = 0;
};

class UsbContext {
public:
    explicit UsbContext(bool enableLibusbDebug = false);
    ~UsbContext();

    UsbContext(const UsbContext&) = delete;
    UsbContext& operator=(const UsbContext&) = delete;

    libusb_context* get() const noexcept { return context_; }

private:
    libusb_context* context_ = nullptr;
};

class UsbDevice {
public:
    UsbDevice(UsbContext& context, libusb_device_handle* handle);
    ~UsbDevice();

    UsbDevice(const UsbDevice&) = delete;
    UsbDevice& operator=(const UsbDevice&) = delete;
    UsbDevice(UsbDevice&& other) noexcept;
    UsbDevice& operator=(UsbDevice&& other) = delete;

    static std::vector<UsbDeviceSummary> enumerate(UsbContext& context);
    static std::unique_ptr<UsbDevice> open(UsbContext& context,
                                           uint16_t vendorId,
                                           uint16_t productId);

    libusb_context* context() const noexcept { return context_.get(); }
    libusb_device_handle* handle() const noexcept { return handle_; }
    libusb_device* device() const noexcept;

    void dumpDescriptors() const;
    EndpointInfo claimInterface(int interfaceNumber,
                                int alternateSetting,
                                uint8_t preferredEndpoint);
    void releaseInterface(int interfaceNumber);

    int controlTransfer(uint8_t bmRequestType,
                        uint8_t bRequest,
                        uint16_t wValue,
                        uint16_t wIndex,
                        uint8_t* data,
                        uint16_t wLength,
                        unsigned int timeoutMs,
                        const std::string& label);

    void bridgeWrite(uint16_t reg, uint8_t value, unsigned int timeoutMs);
    uint8_t bridgeRead(uint16_t reg, unsigned int timeoutMs);

private:
    static std::optional<EndpointInfo> findEndpoint(libusb_device* device,
                                                    int interfaceNumber,
                                                    int alternateSetting,
                                                    uint8_t preferredEndpoint);

    std::string readStringDescriptor(uint8_t index) const;
    void close();

    UsbContext& context_;
    libusb_device_handle* handle_ = nullptr;
    std::vector<int> claimedInterfaces_;
};

} // namespace eyetoy
