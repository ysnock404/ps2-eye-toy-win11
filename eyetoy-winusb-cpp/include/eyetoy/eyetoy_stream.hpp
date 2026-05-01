#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#if __has_include(<libusb.h>)
#include <libusb.h>
#else
#include <libusb-1.0/libusb.h>
#endif

#include "eyetoy/frame_decoder.hpp"
#include "eyetoy/usb_device.hpp"

namespace eyetoy {

struct StreamOptions {
    uint8_t endpointAddress = kDefaultVideoEndpoint;
    int packetSize = kDefaultIsoPacketSize;
    int transferCount = 8;
    int packetsPerTransfer = 8;
    int timeoutMs = 1000;
    uint64_t maxFrames = 0;
    bool filterAllFfPaddingBlocks = true;
    bool verboseTransfers = true;
};

using FrameHandler = std::function<void(const CapturedFrame&)>;

class EyetoyStream {
public:
    EyetoyStream(UsbDevice& device,
                 StreamOptions options,
                 FrameHandler frameHandler);
    ~EyetoyStream();

    EyetoyStream(const EyetoyStream&) = delete;
    EyetoyStream& operator=(const EyetoyStream&) = delete;

    void run(std::atomic_bool& stopRequested);
    void requestStop();
    uint64_t completedFrames() const { return completedFrames_; }

private:
    struct TransferSlot {
        EyetoyStream* owner = nullptr;
        int slotId = 0;
        libusb_transfer* transfer = nullptr;
        std::vector<uint8_t> buffer;
        bool pending = false;
    };

    static void LIBUSB_CALL transferCallback(libusb_transfer* transfer);

    void allocateTransfers();
    void submit(TransferSlot& slot);
    void handleCompletedTransfer(libusb_transfer* transfer);
    void processIsoPacket(const uint8_t* data, int length);
    void appendRaw(const uint8_t* data, int length);
    void appendPayload(const uint8_t* data, int length);
    void finishCurrentFrame(bool complete);
    void cancelTransfers();
    bool shouldStop(const std::atomic_bool& externalStop) const;

    UsbDevice& device_;
    StreamOptions options_;
    FrameHandler frameHandler_;
    std::vector<std::unique_ptr<TransferSlot>> slots_;
    std::atomic_bool stopping_{false};
    std::atomic<int> pendingTransfers_{0};

    bool frameOpen_ = false;
    CapturedFrame currentFrame_;
    uint64_t nextFrameIndex_ = 0;
    uint64_t completedFrames_ = 0;
};

} // namespace eyetoy
