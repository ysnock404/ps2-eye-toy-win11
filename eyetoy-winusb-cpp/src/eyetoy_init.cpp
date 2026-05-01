#include "eyetoy/eyetoy_init.hpp"

#include <algorithm>
#include <chrono>
#include <sstream>
#include <string>
#include <thread>

#include "eyetoy/logging.hpp"

namespace eyetoy {

// Register order follows the public EyeToy-et-MPEG Dump.c sequence for
// 054c:0155 and keeps Linux gspca/ov519 stream reset behavior separate.

namespace {

void bridgePaceDelay() {
    // The Linux OV519 driver also delays register writes for xHCI hosts.
    std::this_thread::sleep_for(std::chrono::microseconds(150));
}

uint8_t scaledWidthRegister(int width) {
    return static_cast<uint8_t>(std::clamp(width / 16, 1, 255));
}

uint8_t scaledHeightRegister(int height) {
    return static_cast<uint8_t>(std::clamp(height / 8, 1, 255));
}

} // namespace

void EyetoyInitializer::bridgeWrite(UsbDevice& device,
                                    uint16_t reg,
                                    uint8_t value,
                                    int timeoutMs) {
    bridgePaceDelay();
    device.bridgeWrite(reg, value, static_cast<unsigned int>(timeoutMs));
}

uint8_t EyetoyInitializer::bridgeRead(UsbDevice& device,
                                      uint16_t reg,
                                      int timeoutMs) {
    bridgePaceDelay();
    return device.bridgeRead(reg, static_cast<unsigned int>(timeoutMs));
}

void EyetoyInitializer::bridgeWriteMasked(UsbDevice& device,
                                          uint16_t reg,
                                          uint8_t value,
                                          uint8_t mask,
                                          int timeoutMs) {
    const uint8_t current = bridgeRead(device, reg, timeoutMs);
    const uint8_t next =
        static_cast<uint8_t>((current & ~mask) | (value & mask));
    bridgeWrite(device, reg, next, timeoutMs);
}

void EyetoyInitializer::i2cWrite(UsbDevice& device,
                                 uint8_t reg,
                                 uint8_t value,
                                 int timeoutMs) {
    log(LogLevel::Trace,
        "OV sensor i2c_w reg=" + hexByte(reg) + " value=" + hexByte(value));
    bridgeWrite(device, 0x42, reg, timeoutMs);
    bridgeWrite(device, 0x45, value, timeoutMs);
    bridgeWrite(device, 0x47, 0x01, timeoutMs);
}

uint8_t EyetoyInitializer::i2cRead(UsbDevice& device,
                                   uint8_t reg,
                                   uint8_t fallback,
                                   int timeoutMs) {
    log(LogLevel::Trace,
        "OV sensor i2c_r reg=" + hexByte(reg) +
            " fallback=" + hexByte(fallback));
    bridgeWrite(device, 0x43, reg, timeoutMs);
    bridgeWrite(device, 0x47, 0x03, timeoutMs);
    bridgeWrite(device, 0x47, 0x05, timeoutMs);
    const uint8_t value = bridgeRead(device, 0x45, timeoutMs);
    log(LogLevel::Debug,
        "OV sensor i2c_r reg=" + hexByte(reg) + " -> " + hexByte(value));
    return value;
}

void EyetoyInitializer::i2cWriteMasked(UsbDevice& device,
                                       uint8_t reg,
                                       uint8_t value,
                                       uint8_t mask,
                                       int timeoutMs) {
    const uint8_t current = i2cRead(device, reg, 0x00, timeoutMs);
    const uint8_t next =
        static_cast<uint8_t>((current & ~mask) | (value & mask));
    i2cWrite(device, reg, next, timeoutMs);
}

void EyetoyInitializer::applyOv7648ModeTweaks(UsbDevice& device,
                                              const InitOptions& options) {
    const int timeoutMs = options.timeoutMs;
    const bool qvga = options.width <= 320 && options.height <= 240;
    if (qvga) {
        return;
    }
    const int modeIndex = 1;

    int frameRateIndex = 5;
    if (options.fps >= 30) {
        frameRateIndex = 0;
    } else if (options.fps >= 25) {
        frameRateIndex = 1;
    } else if (options.fps >= 20) {
        frameRateIndex = 2;
    } else if (options.fps >= 15) {
        frameRateIndex = 3;
    } else if (options.fps >= 10) {
        frameRateIndex = 4;
    }

    static constexpr uint8_t frameRateTable[2][6][3] = {
        {
            {0x04, 0xff, 0x00},
            {0x04, 0x1f, 0x00},
            {0x04, 0x1b, 0x00},
            {0x04, 0x15, 0x00},
            {0x04, 0x09, 0x00},
            {0x04, 0x01, 0x00},
        },
        {
            {0x0c, 0xff, 0x00},
            {0x0c, 0x1f, 0x00},
            {0x0c, 0x1b, 0x00},
            {0x04, 0xff, 0x01},
            {0x04, 0x1f, 0x01},
            {0x04, 0x1b, 0x01},
        },
    };

    std::ostringstream out;
    out << "Applying OV7648 " << (qvga ? "QVGA" : "VGA")
        << " mode tweaks fps=" << options.fps;
    log(LogLevel::Info, out.str());

    // Linux gspca/ov519 uses these masked sensor bits for OV7640/OV7648
    // VGA versus QVGA. The EyeToy-et-MPEG sequence leaves them in QVGA.
    i2cWriteMasked(device, 0x14, qvga ? 0x20 : 0x00, 0x20, timeoutMs);
    i2cWriteMasked(device, 0x28, qvga ? 0x00 : 0x20, 0x20, timeoutMs);
    i2cWriteMasked(device, 0x2d, qvga ? 0x40 : 0x00, 0x40, timeoutMs);
    i2cWriteMasked(device, 0x67, qvga ? 0xf0 : 0x90, 0xf0, timeoutMs);
    i2cWriteMasked(device, 0x74, qvga ? 0x20 : 0x00, 0x20, timeoutMs);
    i2cWriteMasked(device, 0x12, 0x04, 0x06, timeoutMs);

    bridgeWrite(device, 0x20, 0x1d, timeoutMs);
    bridgeWrite(device, 0xa4, frameRateTable[modeIndex][frameRateIndex][0],
                timeoutMs);
    bridgeWrite(device, 0x23, frameRateTable[modeIndex][frameRateIndex][1],
                timeoutMs);
    i2cWrite(device, 0x11, frameRateTable[modeIndex][frameRateIndex][2],
             timeoutMs);
}

void EyetoyInitializer::frameModeInit(UsbDevice& device,
                                      uint8_t cameraClock,
                                      uint8_t comH,
                                      uint8_t comJ,
                                      uint8_t frameRateHigh,
                                      uint8_t frameRateLow,
                                      const InitOptions& options) {
    const int timeoutMs = options.timeoutMs;
    std::ostringstream out;
    out << "Applying OV519 frame mode " << options.width << 'x'
        << options.height << " cameraClock=" << hexByte(cameraClock)
        << " comH=" << hexByte(comH) << " comJ=" << hexByte(comJ)
        << " frar=" << hexByte(frameRateHigh) << ':' << hexByte(frameRateLow);
    log(LogLevel::Info, out.str());

    bridgeWrite(device, 0x16, 0x00, timeoutMs);

    i2cWrite(device, 0x24, 0x30, timeoutMs);
    i2cWrite(device, 0x25, 0x7a, timeoutMs);
    i2cWrite(device, 0x67, 0x14, timeoutMs);
    i2cWrite(device, 0x74, 0x20, timeoutMs);

    bridgeWrite(device, 0x59, cameraClock, timeoutMs);

    i2cWrite(device, 0x28, comH, timeoutMs);
    i2cWrite(device, 0x2d, comJ, timeoutMs);
    i2cWrite(device, 0x11, 0x00, timeoutMs);

    bridgeWrite(device, 0xa2, 0x20, timeoutMs);
    bridgeWrite(device, 0xa3, 0x20, timeoutMs);
    bridgeWrite(device, 0xe1, 0x30, timeoutMs);
    bridgeWrite(device, 0xe2, 0x78, timeoutMs);
    bridgeWrite(device, 0xa4, 0x04, timeoutMs);
    bridgeWrite(device, 0xa5, 0x20, timeoutMs);
    bridgeWrite(device, 0xe0, 0x00, timeoutMs);
    bridgeWrite(device, 0xe3, 0xef, timeoutMs);
    bridgeWrite(device, 0xe4, 0x82, timeoutMs);
    bridgeWrite(device, 0xe5, 0x82, timeoutMs);
    bridgeWrite(device, 0xe7, 0x04, timeoutMs);
    bridgeWrite(device, 0xe8, 0x04, timeoutMs);

    i2cWrite(device, 0x2a, frameRateHigh, timeoutMs);
    i2cWrite(device, 0x2b, frameRateLow, timeoutMs);
    i2cWrite(device, 0x2a, frameRateHigh, timeoutMs);
    i2cWrite(device, 0x2b, frameRateLow, timeoutMs);

    bridgeWrite(device, 0x51, 0x00, timeoutMs);

    bridgeWrite(device, 0x10, scaledWidthRegister(options.width), timeoutMs);
    bridgeWrite(device, 0x11, scaledHeightRegister(options.height), timeoutMs);
    bridgeWrite(device, 0x12, 0x00, timeoutMs);
    bridgeWrite(device, 0x13, 0x00, timeoutMs);
    bridgeWrite(device, 0x14, 0x00, timeoutMs);
    bridgeWrite(device, 0x15, 0x00, timeoutMs);
    bridgeWrite(device, 0x25, 0x01, timeoutMs); // YUV411 input mode.
}

void EyetoyInitializer::sensorAndBridgeInit(UsbDevice& device, int timeoutMs) {
    log(LogLevel::Info, "Applying EyeToy OV519/OV7648 sensor init sequence");

    bridgeWrite(device, 0x5a, 0x6d, timeoutMs);
    bridgeWrite(device, 0x53, 0xff, timeoutMs);
    bridgeWrite(device, 0x54, 0xff, timeoutMs);
    bridgeWrite(device, 0x5d, 0x03, timeoutMs);
    bridgeWrite(device, 0x51, 0x0f, timeoutMs);
    bridgeWrite(device, 0x51, 0x00, timeoutMs);
    bridgeWrite(device, 0x5d, 0x03, timeoutMs);
    bridgeWrite(device, 0x53, 0x9f, timeoutMs);
    bridgeWrite(device, 0x54, 0x0f, timeoutMs);
    bridgeWrite(device, 0x37, 0x00, timeoutMs);
    bridgeWrite(device, 0x20, 0x0d, timeoutMs);
    bridgeWrite(device, 0x21, 0x38, timeoutMs);
    bridgeWrite(device, 0x55, 0x02, timeoutMs);
    bridgeWrite(device, 0x22, 0x1d, timeoutMs);
    bridgeWrite(device, 0x17, 0x50, timeoutMs);
    bridgeWrite(device, 0x37, 0x01, timeoutMs);
    bridgeWrite(device, 0x40, 0xff, timeoutMs);
    bridgeWrite(device, 0x46, 0x00, timeoutMs);
    bridgeWrite(device, 0x48, 0x00, timeoutMs);
    bridgeWrite(device, 0x72, 0xee, timeoutMs);
    bridgeWrite(device, 0x71, 0x00, timeoutMs);
    bridgeWrite(device, 0x26, 0x00, timeoutMs);
    bridgeWrite(device, 0x23, 0xff, timeoutMs);
    bridgeWrite(device, 0x23, 0xff, timeoutMs);

    bridgeWrite(device, 0x41, 0x42, timeoutMs);
    bridgeWrite(device, 0x44, 0x43, timeoutMs);

    i2cWrite(device, 0x12, 0x80, timeoutMs);

    static_cast<void>(i2cRead(device, 0x00, 0x00, timeoutMs));
    static_cast<void>(i2cRead(device, 0x1c, 0x7f, timeoutMs));
    static_cast<void>(i2cRead(device, 0x1d, 0xa2, timeoutMs));
    static_cast<void>(i2cRead(device, 0x1c, 0x7f, timeoutMs));
    static_cast<void>(i2cRead(device, 0x1d, 0xa2, timeoutMs));

    i2cWrite(device, 0x12, 0x80, timeoutMs);
    i2cWrite(device, 0x12, 0x80, timeoutMs);
    i2cWrite(device, 0x12, 0x80, timeoutMs);

    i2cWrite(device, 0x03, 0xa4, timeoutMs);
    i2cWrite(device, 0x04, 0x30, timeoutMs);
    i2cWrite(device, 0x05, 0x88, timeoutMs);
    i2cWrite(device, 0x06, 0x60, timeoutMs);
    i2cWrite(device, 0x11, 0x00, timeoutMs);
    i2cWrite(device, 0x12, 0x05, timeoutMs);

    static_cast<void>(i2cRead(device, 0x00, 0x00, timeoutMs));

    i2cWrite(device, 0x00, 0x00, timeoutMs);
    i2cWrite(device, 0x10, 0x82, timeoutMs);
    i2cWrite(device, 0x13, 0xa3, timeoutMs);
    i2cWrite(device, 0x14, 0x24, timeoutMs);
    i2cWrite(device, 0x15, 0x14, timeoutMs);
    i2cWrite(device, 0x1f, 0x41, timeoutMs);
    i2cWrite(device, 0x23, 0xde, timeoutMs);
    i2cWrite(device, 0x26, 0xa2, timeoutMs);
    i2cWrite(device, 0x27, 0xe2, timeoutMs);
    i2cWrite(device, 0x28, 0x20, timeoutMs);
    i2cWrite(device, 0x2f, 0x9d, timeoutMs);
    i2cWrite(device, 0x30, 0x00, timeoutMs);
    i2cWrite(device, 0x31, 0xc4, timeoutMs);
    i2cWrite(device, 0x60, 0xa6, timeoutMs);
    i2cWrite(device, 0x61, 0xe0, timeoutMs);
    i2cWrite(device, 0x62, 0x88, timeoutMs);
    i2cWrite(device, 0x63, 0x11, timeoutMs);
    i2cWrite(device, 0x64, 0x89, timeoutMs);
    i2cWrite(device, 0x65, 0x00, timeoutMs);
    i2cWrite(device, 0x67, 0x94, timeoutMs);
    i2cWrite(device, 0x68, 0x7a, timeoutMs);
    i2cWrite(device, 0x69, 0x08, timeoutMs);
    i2cWrite(device, 0x6c, 0x11, timeoutMs);
    i2cWrite(device, 0x6d, 0x33, timeoutMs);
    i2cWrite(device, 0x6e, 0x22, timeoutMs);
    i2cWrite(device, 0x6f, 0x00, timeoutMs);
    i2cWrite(device, 0x74, 0x20, timeoutMs);
    i2cWrite(device, 0x75, 0x06, timeoutMs);
    i2cWrite(device, 0x77, 0xc4, timeoutMs);

    i2cWrite(device, 0x14, 0x24, timeoutMs);
    i2cWrite(device, 0x26, 0xa2, timeoutMs);

    i2cWrite(device, 0x17, 0x1c, timeoutMs);
    i2cWrite(device, 0x18, 0xbc, timeoutMs);

    i2cWrite(device, 0x12, 0x45, timeoutMs);
    i2cWrite(device, 0x20, 0xd2, timeoutMs);
    i2cWrite(device, 0x15, 0x00, timeoutMs);

    InitOptions qvga;
    qvga.width = 320;
    qvga.height = 240;
    qvga.fps = 30;
    qvga.timeoutMs = timeoutMs;
    frameModeInit(device, 0x00, 0x20, 0x01, 0x10, 0x00, qvga);

    bridgeWrite(device, 0xa0, 0x42, timeoutMs);
    bridgeWrite(device, 0x51, 0x00, timeoutMs);
}

void EyetoyInitializer::initialize(UsbDevice& device,
                                   const InitOptions& options) {
    log(LogLevel::Info, "Starting EyeToy initialization");

    sensorAndBridgeInit(device, options.timeoutMs);
    if (options.repeatSensorInit) {
        sensorAndBridgeInit(device, options.timeoutMs);
    }

    frameModeInit(device, 0x02, 0x00, 0x41, 0x90, 0x98, options);
    applyOv7648ModeTweaks(device, options);
    startStreaming(device, options.timeoutMs);

    log(LogLevel::Info, "EyeToy initialization complete");
}

void EyetoyInitializer::startStreaming(UsbDevice& device, int timeoutMs) {
    log(LogLevel::Info, "Restarting OV519 stream path");
    bridgeWrite(device, 0x51, 0x0f, timeoutMs);
    bridgeWrite(device, 0x51, 0x00, timeoutMs);
    bridgeWrite(device, 0x22, 0x1d, timeoutMs);
    setLed(device, true, timeoutMs);
}

void EyetoyInitializer::stopStreaming(UsbDevice& device, int timeoutMs) {
    log(LogLevel::Info, "Stopping OV519 stream path");
    setLed(device, false, timeoutMs);
    bridgeWrite(device, 0x51, 0x0f, timeoutMs);
    bridgeWrite(device, 0x51, 0x00, timeoutMs);
    bridgeWrite(device, 0x22, 0x00, timeoutMs);
}

void EyetoyInitializer::setLed(UsbDevice& device, bool on, int timeoutMs) {
    log(LogLevel::Info,
        std::string("Setting EyeToy red LED ") + (on ? "on" : "off"));
    // OV519 GPIO bit 0 drives the EyeToy red LED.
    bridgeWrite(device, 0x72, 0xee, timeoutMs);
    bridgeWriteMasked(device, 0x71, on ? 0x01 : 0x00, 0x01, timeoutMs);
}

} // namespace eyetoy
