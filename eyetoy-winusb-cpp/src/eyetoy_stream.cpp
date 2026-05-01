#include "eyetoy/eyetoy_stream.hpp"

#include <algorithm>
#include <cstring>
#include <sstream>
#include <stdexcept>
#include <utility>

#include "eyetoy/logging.hpp"

namespace eyetoy {

namespace {

bool isFrameMarker(const uint8_t* data, int length, uint8_t marker) {
    return length >= 16 && data[0] == 0xff && data[1] == 0xff &&
           data[2] == 0xff && data[3] == marker;
}

bool isAllFfBlock(const uint8_t* data, int length) {
    return length > 0 &&
           std::all_of(data, data + length,
                       [](uint8_t value) { return value == 0xff; });
}

std::string transferStatusName(libusb_transfer_status status) {
    switch (status) {
    case LIBUSB_TRANSFER_COMPLETED:
        return "completed";
    case LIBUSB_TRANSFER_ERROR:
        return "error";
    case LIBUSB_TRANSFER_TIMED_OUT:
        return "timed_out";
    case LIBUSB_TRANSFER_CANCELLED:
        return "cancelled";
    case LIBUSB_TRANSFER_STALL:
        return "stall";
    case LIBUSB_TRANSFER_NO_DEVICE:
        return "no_device";
    case LIBUSB_TRANSFER_OVERFLOW:
        return "overflow";
    }
    return "unknown";
}

} // namespace

EyetoyStream::EyetoyStream(UsbDevice& device,
                           StreamOptions options,
                           FrameHandler frameHandler)
    : device_(device),
      options_(std::move(options)),
      frameHandler_(std::move(frameHandler)) {
    if (options_.packetSize <= 0) {
        throw std::invalid_argument("packetSize must be positive");
    }
    if (options_.transferCount <= 0 || options_.packetsPerTransfer <= 0) {
        throw std::invalid_argument(
            "transferCount and packetsPerTransfer must be positive");
    }
}

EyetoyStream::~EyetoyStream() {
    requestStop();
    cancelTransfers();
    for (auto& slot : slots_) {
        if (slot->transfer != nullptr) {
            libusb_free_transfer(slot->transfer);
            slot->transfer = nullptr;
        }
    }
}

void EyetoyStream::requestStop() {
    stopping_.store(true, std::memory_order_relaxed);
}

void EyetoyStream::allocateTransfers() {
    if (!slots_.empty()) {
        return;
    }

    slots_.reserve(static_cast<size_t>(options_.transferCount));
    const int transferLength = options_.packetSize * options_.packetsPerTransfer;

    for (int i = 0; i < options_.transferCount; ++i) {
        auto slot = std::make_unique<TransferSlot>();
        slot->owner = this;
        slot->slotId = i;
        slot->buffer.resize(static_cast<size_t>(transferLength));
        slot->transfer = libusb_alloc_transfer(options_.packetsPerTransfer);
        if (slot->transfer == nullptr) {
            throw std::runtime_error("libusb_alloc_transfer returned null");
        }
        slots_.push_back(std::move(slot));
    }
}

void EyetoyStream::submit(TransferSlot& slot) {
    std::fill(slot.buffer.begin(), slot.buffer.end(), 0);

    libusb_fill_iso_transfer(
        slot.transfer,
        device_.handle(),
        options_.endpointAddress,
        slot.buffer.data(),
        static_cast<int>(slot.buffer.size()),
        options_.packetsPerTransfer,
        &EyetoyStream::transferCallback,
        &slot,
        static_cast<unsigned int>(options_.timeoutMs));
    libusb_set_iso_packet_lengths(slot.transfer, options_.packetSize);

    const int ret = libusb_submit_transfer(slot.transfer);
    if (ret != LIBUSB_SUCCESS) {
        throw UsbError("libusb_submit_transfer", ret);
    }

    slot.pending = true;
    pendingTransfers_.fetch_add(1, std::memory_order_relaxed);

    if (options_.verboseTransfers) {
        log(LogLevel::Debug,
            "Submitted iso transfer slot=" + std::to_string(slot.slotId) +
                " packets=" + std::to_string(options_.packetsPerTransfer) +
                " packetSize=" + std::to_string(options_.packetSize));
    }
}

void LIBUSB_CALL EyetoyStream::transferCallback(libusb_transfer* transfer) {
    auto* slot = static_cast<TransferSlot*>(transfer->user_data);
    if (slot == nullptr || slot->owner == nullptr) {
        return;
    }
    slot->owner->handleCompletedTransfer(transfer);
}

void EyetoyStream::handleCompletedTransfer(libusb_transfer* transfer) {
    auto* slot = static_cast<TransferSlot*>(transfer->user_data);
    if (slot == nullptr) {
        return;
    }

    slot->pending = false;
    pendingTransfers_.fetch_sub(1, std::memory_order_relaxed);

    if (options_.verboseTransfers) {
        std::ostringstream out;
        out << "Iso transfer slot=" << slot->slotId
            << " status=" << transferStatusName(transfer->status)
            << " actualLength=" << transfer->actual_length
            << " isoPackets=" << transfer->num_iso_packets;
        log(transfer->status == LIBUSB_TRANSFER_COMPLETED ? LogLevel::Debug
                                                          : LogLevel::Warning,
            out.str());
    }

    if (transfer->status == LIBUSB_TRANSFER_COMPLETED) {
        for (int i = 0; i < transfer->num_iso_packets; ++i) {
            const libusb_iso_packet_descriptor& packet =
                transfer->iso_packet_desc[i];
            if (options_.verboseTransfers) {
                std::ostringstream packetLog;
                packetLog << "  packet " << i
                          << " status=" << transferStatusName(packet.status)
                          << " requested=" << packet.length
                          << " actual=" << packet.actual_length;
                log(LogLevel::Trace, packetLog.str());
            }

            if (packet.status != LIBUSB_TRANSFER_COMPLETED ||
                packet.actual_length <= 0) {
                continue;
            }

            const auto* packetData = libusb_get_iso_packet_buffer_simple(
                transfer, static_cast<unsigned int>(i));
            if (packetData == nullptr) {
                continue;
            }
            processIsoPacket(packetData, packet.actual_length);
        }
    }

    if (!stopping_.load(std::memory_order_relaxed)) {
        try {
            submit(*slot);
        } catch (const std::exception& ex) {
            log(LogLevel::Error,
                "Failed to resubmit iso transfer: " + std::string(ex.what()));
            requestStop();
        }
    }
}

void EyetoyStream::run(std::atomic_bool& stopRequested) {
    allocateTransfers();
    stopping_.store(false, std::memory_order_relaxed);
    completedFrames_ = 0;
    nextFrameIndex_ = 0;
    frameOpen_ = false;

    log(LogLevel::Info,
        "Starting isochronous reads on endpoint " +
            hexByte(options_.endpointAddress));

    for (auto& slot : slots_) {
        submit(*slot);
    }

    while (!shouldStop(stopRequested)) {
        timeval timeout{};
        timeout.tv_sec = 0;
        timeout.tv_usec = 50'000;
        const int ret = libusb_handle_events_timeout_completed(
            device_.context(), &timeout, nullptr);
        if (ret != LIBUSB_SUCCESS && ret != LIBUSB_ERROR_INTERRUPTED) {
            throw UsbError("libusb_handle_events_timeout_completed", ret);
        }
    }

    requestStop();
    cancelTransfers();

    while (pendingTransfers_.load(std::memory_order_relaxed) > 0) {
        timeval timeout{};
        timeout.tv_sec = 0;
        timeout.tv_usec = 50'000;
        const int ret = libusb_handle_events_timeout_completed(
            device_.context(), &timeout, nullptr);
        if (ret != LIBUSB_SUCCESS && ret != LIBUSB_ERROR_INTERRUPTED) {
            throw UsbError("libusb_handle_events_timeout_completed", ret);
        }
    }

    if (frameOpen_) {
        finishCurrentFrame(false);
    }

    log(LogLevel::Info,
        "Stopped isochronous reads after " +
            std::to_string(completedFrames_) + " completed frames");
}

bool EyetoyStream::shouldStop(const std::atomic_bool& externalStop) const {
    if (stopping_.load(std::memory_order_relaxed) ||
        externalStop.load(std::memory_order_relaxed)) {
        return true;
    }
    return options_.maxFrames != 0 && completedFrames_ >= options_.maxFrames;
}

void EyetoyStream::cancelTransfers() {
    for (auto& slot : slots_) {
        if (slot->pending && slot->transfer != nullptr) {
            const int ret = libusb_cancel_transfer(slot->transfer);
            if (ret != LIBUSB_SUCCESS && ret != LIBUSB_ERROR_NOT_FOUND) {
                log(LogLevel::Warning,
                    "libusb_cancel_transfer slot=" +
                        std::to_string(slot->slotId) + " failed: " +
                        libusb_error_name(ret));
            }
        }
    }
}

void EyetoyStream::processIsoPacket(const uint8_t* data, int length) {
    if (length <= 0) {
        return;
    }

    if (options_.verboseTransfers && shouldLog(LogLevel::Trace)) {
        log(LogLevel::Trace,
            "Iso packet first bytes: " +
                bytesToHex(data, static_cast<size_t>(length), 32));
    }

    if (isFrameMarker(data, length, 0x50)) {
        if (frameOpen_) {
            log(LogLevel::Warning,
                "SOF received before EOF; closing previous frame");
            finishCurrentFrame(false);
        }

        currentFrame_ = CapturedFrame{};
        currentFrame_.index = nextFrameIndex_++;
        currentFrame_.hasSof = true;
        std::copy_n(data, 16, currentFrame_.sofHeader.begin());
        currentFrame_.initialWithoutData = data[9] != 0;
        frameOpen_ = true;

        appendRaw(data, length);
        appendPayload(data + 16, length - 16);

        log(LogLevel::Debug,
            "SOF frame=" + std::to_string(currentFrame_.index) +
                " initialFlag=" +
                std::to_string(static_cast<int>(currentFrame_.initialWithoutData)));
        return;
    }

    if (isFrameMarker(data, length, 0x51)) {
        if (!frameOpen_) {
            log(LogLevel::Warning, "EOF received without open frame");
            return;
        }

        currentFrame_.hasEof = true;
        std::copy_n(data, 16, currentFrame_.eofHeader.begin());
        currentFrame_.initialWithoutData =
            currentFrame_.initialWithoutData || data[9] != 0;
        currentFrame_.eofPayloadBytes =
            static_cast<uint32_t>(data[14] | (data[15] << 8)) * 8U;
        appendRaw(data, length);

        log(LogLevel::Debug,
            "EOF frame=" + std::to_string(currentFrame_.index) +
                " eofPayloadBytes=" +
                std::to_string(currentFrame_.eofPayloadBytes) +
                " actualPayloadBytes=" +
                std::to_string(currentFrame_.payload.size()));
        finishCurrentFrame(true);
        return;
    }

    if (!frameOpen_) {
        log(LogLevel::Trace,
            "Dropping packet before first SOF, length=" +
                std::to_string(length));
        return;
    }

    appendRaw(data, length);
    appendPayload(data, length);
}

void EyetoyStream::appendRaw(const uint8_t* data, int length) {
    if (length <= 0) {
        return;
    }
    currentFrame_.rawOv519.insert(currentFrame_.rawOv519.end(),
                                  data, data + length);
}

void EyetoyStream::appendPayload(const uint8_t* data, int length) {
    if (length <= 0) {
        return;
    }

    if (!options_.filterAllFfPaddingBlocks) {
        currentFrame_.payload.insert(currentFrame_.payload.end(), data,
                                     data + length);
        return;
    }

    int offset = 0;
    while (offset < length) {
        const int chunk = std::min(16, length - offset);
        if (!isAllFfBlock(data + offset, chunk)) {
            currentFrame_.payload.insert(currentFrame_.payload.end(),
                                         data + offset,
                                         data + offset + chunk);
        }
        offset += chunk;
    }
}

void EyetoyStream::finishCurrentFrame(bool complete) {
    if (!frameOpen_) {
        return;
    }

    CapturedFrame finished = std::move(currentFrame_);
    frameOpen_ = false;
    currentFrame_ = CapturedFrame{};

    if (complete && finished.hasEof && finished.eofPayloadBytes > 0 &&
        finished.eofPayloadBytes < finished.payload.size()) {
        log(LogLevel::Debug,
            "Trimming frame " + std::to_string(finished.index) +
                " payload from " + std::to_string(finished.payload.size()) +
                " to EOF-declared " +
                std::to_string(finished.eofPayloadBytes) + " bytes");
        finished.payload.resize(finished.eofPayloadBytes);
    }

    if (!complete) {
        log(LogLevel::Warning,
            "Delivering incomplete frame " + std::to_string(finished.index));
    }

    if (!finished.initialWithoutData && !finished.payload.empty()) {
        frameHandler_(finished);
        ++completedFrames_;
    } else {
        log(LogLevel::Debug,
            "Skipping initial/empty frame " + std::to_string(finished.index));
    }
}

} // namespace eyetoy
