#pragma once

#include <cstdint>

#include "eyetoy/usb_device.hpp"

namespace eyetoy {

struct InitOptions {
    int width = 320;
    int height = 240;
    int fps = 30;
    int timeoutMs = 500;
    bool repeatSensorInit = true;
};

class EyetoyInitializer {
public:
    static void initialize(UsbDevice& device, const InitOptions& options);
    static void startStreaming(UsbDevice& device, int timeoutMs = 500);
    static void stopStreaming(UsbDevice& device, int timeoutMs = 500);
    static void setLed(UsbDevice& device, bool on, int timeoutMs = 500);

private:
    static void bridgeWrite(UsbDevice& device,
                            uint16_t reg,
                            uint8_t value,
                            int timeoutMs);
    static uint8_t bridgeRead(UsbDevice& device,
                              uint16_t reg,
                              int timeoutMs);
    static void bridgeWriteMasked(UsbDevice& device,
                                  uint16_t reg,
                                  uint8_t value,
                                  uint8_t mask,
                                  int timeoutMs);
    static void i2cWrite(UsbDevice& device,
                         uint8_t reg,
                         uint8_t value,
                         int timeoutMs);
    static void i2cWriteMasked(UsbDevice& device,
                               uint8_t reg,
                               uint8_t value,
                               uint8_t mask,
                               int timeoutMs);
    static uint8_t i2cRead(UsbDevice& device,
                           uint8_t reg,
                           uint8_t fallback,
                           int timeoutMs);
    static void sensorAndBridgeInit(UsbDevice& device, int timeoutMs);
    static void applyOv7648ModeTweaks(UsbDevice& device,
                                      const InitOptions& options);
    static void frameModeInit(UsbDevice& device,
                              uint8_t cameraClock,
                              uint8_t comH,
                              uint8_t comJ,
                              uint8_t frameRateHigh,
                              uint8_t frameRateLow,
                              const InitOptions& options);
};

} // namespace eyetoy
