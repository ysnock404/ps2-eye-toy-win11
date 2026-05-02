#include <atomic>
#include <csignal>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include <opencv2/highgui.hpp>

#include "eyetoy/eyetoy_init.hpp"
#include "eyetoy/eyetoy_stream.hpp"
#include "eyetoy/frame_decoder.hpp"
#include "eyetoy/ipu_mpeg_converter.hpp"
#include "eyetoy/logging.hpp"
#include "eyetoy/mpeg_ts_streamer.hpp"
#include "eyetoy/usb_device.hpp"

namespace {

std::atomic_bool g_stopRequested{false};

void signalHandler(int) {
    g_stopRequested.store(true, std::memory_order_relaxed);
}

uint32_t parseNumber(const std::string& value) {
    size_t parsed = 0;
    const unsigned long result = std::stoul(value, &parsed, 0);
    if (parsed != value.size()) {
        throw std::invalid_argument("Invalid number: " + value);
    }
    return static_cast<uint32_t>(result);
}

struct AppOptions {
    uint16_t vid = eyetoy::kSonyVendorId;
    uint16_t pid = eyetoy::kNamtaiVideoProductId;
    int interfaceNumber = eyetoy::kDefaultVideoInterface;
    int alternateSetting = eyetoy::kDefaultVideoAlternate;
    uint8_t endpoint = eyetoy::kDefaultVideoEndpoint;
    int width = 320;
    int height = 240;
    int transferCount = 8;
    int packetsPerTransfer = 8;
    uint64_t frames = 0;
    std::filesystem::path outputDirectory = "dumps";
    std::filesystem::path ffmpegPath;
    std::string mpegTsUrl;
    int streamFps = 30;
    int outputWidth = 0;
    int outputHeight = 0;
    uint64_t mpegFailureLimit = 90;
    bool preview = true;
    bool saveFrames = true;
    bool listOnly = false;
    bool descriptorsOnly = false;
    bool ledOffOnly = false;
    bool libusbDebug = false;
    bool filterPadding = true;
    eyetoy::LogLevel logLevel = eyetoy::LogLevel::Debug;
};

void printUsage() {
    std::cout
        << "Sony PS2 EyeToy Namtai WinUSB/libusb capture tool\n\n"
        << "Usage:\n"
        << "  eyetoy_winusb [options]\n\n"
        << "Options:\n"
        << "  --list                 Enumerate USB devices and exit\n"
        << "  --descriptors-only     Dump EyeToy descriptors and exit\n"
        << "  --led-off              Stop OV519 stream path, turn red LED off, and exit\n"
        << "  --vid 0x054c           USB vendor ID\n"
        << "  --pid 0x0155           USB product ID\n"
        << "  --interface 0          Video interface number, usually MI_00\n"
        << "  --alt 4                Alternate setting, default 4 / 896 bytes\n"
        << "  --endpoint 0x81        Isochronous IN endpoint\n"
        << "  --width 320            Sensor capture width\n"
        << "  --height 240           Sensor capture height\n"
        << "  --frames N             Stop after N complete frames, 0 = until Esc/Ctrl+C\n"
        << "  --out dumps            Output directory for raw and payload dumps\n"
        << "  --no-save              Do not write raw/payload frame dumps\n"
        << "  --mpegts URL           Stream MPEG-TS to URL, e.g. udp://127.0.0.1:5000?pkt_size=1316\n"
        << "  --ffmpeg PATH          ffmpeg.exe path for --mpegts\n"
        << "  --stream-fps 30        Camera and MPEG-TS stream FPS target\n"
        << "  --output-width 640     Scale MPEG-TS output width, optional\n"
        << "  --output-height 480    Scale MPEG-TS output height, optional\n"
        << "  --mpeg-failure-limit 90 Exit after N consecutive MPEG decode failures, 0 = never\n"
        << "  --no-preview           Capture and dump without cv::imshow\n"
        << "  --no-padding-filter    Keep 16-byte 0xff padding blocks in payload dumps\n"
        << "  --transfer-count N     Number of queued libusb transfers\n"
        << "  --packets-per-transfer N Iso packets per queued transfer\n"
        << "  --quiet                Only warnings and errors\n"
        << "  --trace                Include packet-level hex logging\n"
        << "  --libusb-debug         Enable libusb internal debug logs\n"
        << "  --help                 Show this help\n";
}

AppOptions parseArgs(int argc, char** argv) {
    AppOptions options;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        auto requireValue = [&](const std::string& name) -> std::string {
            if (i + 1 >= argc) {
                throw std::invalid_argument(name + " requires a value");
            }
            return argv[++i];
        };

        if (arg == "--help" || arg == "-h") {
            printUsage();
            std::exit(0);
        } else if (arg == "--list") {
            options.listOnly = true;
        } else if (arg == "--descriptors-only") {
            options.descriptorsOnly = true;
        } else if (arg == "--led-off") {
            options.ledOffOnly = true;
        } else if (arg == "--vid") {
            options.vid = static_cast<uint16_t>(parseNumber(requireValue(arg)));
        } else if (arg == "--pid") {
            options.pid = static_cast<uint16_t>(parseNumber(requireValue(arg)));
        } else if (arg == "--interface") {
            options.interfaceNumber =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--alt") {
            options.alternateSetting =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--endpoint") {
            options.endpoint =
                static_cast<uint8_t>(parseNumber(requireValue(arg)));
        } else if (arg == "--width") {
            options.width = static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--height") {
            options.height = static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--frames") {
            options.frames = parseNumber(requireValue(arg));
        } else if (arg == "--out") {
            options.outputDirectory = requireValue(arg);
        } else if (arg == "--no-save") {
            options.saveFrames = false;
        } else if (arg == "--mpegts") {
            options.mpegTsUrl = requireValue(arg);
        } else if (arg == "--ffmpeg") {
            options.ffmpegPath = requireValue(arg);
        } else if (arg == "--stream-fps") {
            options.streamFps =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--output-width") {
            options.outputWidth =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--output-height") {
            options.outputHeight =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--mpeg-failure-limit") {
            options.mpegFailureLimit = parseNumber(requireValue(arg));
        } else if (arg == "--transfer-count") {
            options.transferCount =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--packets-per-transfer") {
            options.packetsPerTransfer =
                static_cast<int>(parseNumber(requireValue(arg)));
        } else if (arg == "--no-preview") {
            options.preview = false;
        } else if (arg == "--no-padding-filter") {
            options.filterPadding = false;
        } else if (arg == "--quiet") {
            options.logLevel = eyetoy::LogLevel::Warning;
        } else if (arg == "--trace") {
            options.logLevel = eyetoy::LogLevel::Trace;
        } else if (arg == "--libusb-debug") {
            options.libusbDebug = true;
        } else {
            throw std::invalid_argument("Unknown option: " + arg);
        }
    }

    return options;
}

void listDevices(const std::vector<eyetoy::UsbDeviceSummary>& devices) {
    for (const auto& dev : devices) {
        std::cout << "bus " << static_cast<int>(dev.bus)
                  << " addr " << static_cast<int>(dev.address)
                  << " VID:PID " << eyetoy::hexWord(dev.vendorId)
                  << ':' << eyetoy::hexWord(dev.productId)
                  << " class/sub/proto " << eyetoy::hexByte(dev.deviceClass)
                  << '/' << eyetoy::hexByte(dev.deviceSubClass)
                  << '/' << eyetoy::hexByte(dev.deviceProtocol)
                  << " configs " << static_cast<int>(dev.configurationCount);
        if (dev.vendorId == eyetoy::kSonyVendorId &&
            dev.productId == eyetoy::kNamtaiVideoProductId) {
            std::cout << "  <Sony EyeToy video>";
        }
        std::cout << '\n';
    }
}

} // namespace

int main(int argc, char** argv) {
    try {
        const AppOptions options = parseArgs(argc, argv);
        eyetoy::setLogLevel(options.logLevel);
        std::signal(SIGINT, signalHandler);
        std::signal(SIGTERM, signalHandler);

        eyetoy::UsbContext context(options.libusbDebug);
        const auto devices = eyetoy::UsbDevice::enumerate(context);
        if (options.listOnly || eyetoy::shouldLog(eyetoy::LogLevel::Info)) {
            listDevices(devices);
        }

        if (options.listOnly) {
            return 0;
        }

        auto device = eyetoy::UsbDevice::open(context, options.vid,
                                              options.pid);
        if (options.descriptorsOnly ||
            eyetoy::shouldLog(eyetoy::LogLevel::Info)) {
            device->dumpDescriptors();
        }

        if (options.descriptorsOnly) {
            return 0;
        }

        if (options.ledOffOnly) {
            eyetoy::EyetoyInitializer::stopStreaming(*device);
            return 0;
        }

        const eyetoy::EndpointInfo endpoint = device->claimInterface(
            options.interfaceNumber, options.alternateSetting,
            options.endpoint);
        bool cameraStreaming = false;
        auto stopCameraStreaming = [&]() {
            if (!cameraStreaming) {
                return;
            }
            try {
                eyetoy::EyetoyInitializer::stopStreaming(*device);
            } catch (const std::exception& ex) {
                eyetoy::log(eyetoy::LogLevel::Warning,
                            "Failed to stop EyeToy stream cleanly: " +
                                std::string(ex.what()));
            }
            cameraStreaming = false;
        };

        eyetoy::InitOptions initOptions;
        initOptions.width = options.width;
        initOptions.height = options.height;
        initOptions.fps = options.streamFps;
        eyetoy::EyetoyInitializer::initialize(*device, initOptions);
        cameraStreaming = true;

        eyetoy::FrameDecoderOptions decoderOptions;
        decoderOptions.width = options.width;
        decoderOptions.height = options.height;
        decoderOptions.outputDirectory = options.outputDirectory;
        decoderOptions.saveRaw = options.saveFrames;
        decoderOptions.savePayload = options.saveFrames;
        eyetoy::FrameDecoder decoder(decoderOptions);

        std::unique_ptr<eyetoy::IpuMpegConverter> ipuConverter;
        std::unique_ptr<eyetoy::MpegTsStreamer> mpegStreamer;
        if (!options.mpegTsUrl.empty()) {
            ipuConverter = std::make_unique<eyetoy::IpuMpegConverter>(
                options.outputDirectory / "runtime");

            eyetoy::MpegTsStreamerOptions streamerOptions;
            streamerOptions.ffmpegPath = options.ffmpegPath;
            streamerOptions.outputUrl = options.mpegTsUrl;
            streamerOptions.fps = options.streamFps;
            streamerOptions.outputWidth = options.outputWidth;
            streamerOptions.outputHeight = options.outputHeight;
            mpegStreamer =
                std::make_unique<eyetoy::MpegTsStreamer>(streamerOptions);
        }

        eyetoy::StreamOptions streamOptions;
        streamOptions.endpointAddress = endpoint.address;
        streamOptions.packetSize = endpoint.maxPacketSize;
        streamOptions.transferCount = options.transferCount;
        streamOptions.packetsPerTransfer = options.packetsPerTransfer;
        streamOptions.maxFrames = options.frames;
        streamOptions.filterAllFfPaddingBlocks = options.filterPadding;

        uint64_t successfulMpegFrames = 0;
        uint64_t consecutiveMpegFailures = 0;
        std::string streamFatalError;

        eyetoy::EyetoyStream stream(
            *device, streamOptions,
            [&](const eyetoy::CapturedFrame& frame) {
                if (!streamFatalError.empty()) {
                    return;
                }

                if (mpegStreamer && ipuConverter) {
                    if (auto mpeg = ipuConverter->convert(frame.payload,
                                                          frame.index)) {
                        successfulMpegFrames++;
                        consecutiveMpegFailures = 0;
                        try {
                            mpegStreamer->write(*mpeg);
                        } catch (const std::exception& ex) {
                            streamFatalError =
                                "MPEG streamer write failed: " +
                                std::string(ex.what());
                            g_stopRequested.store(true,
                                                  std::memory_order_relaxed);
                        }
                    } else if (successfulMpegFrames > 0 &&
                               options.mpegFailureLimit > 0) {
                        consecutiveMpegFailures++;
                        if (consecutiveMpegFailures >=
                            options.mpegFailureLimit) {
                            streamFatalError =
                                "MPEG/IPU decoder stalled after " +
                                std::to_string(consecutiveMpegFailures) +
                                " consecutive failed frames; restart needed";
                            g_stopRequested.store(true,
                                                  std::memory_order_relaxed);
                        }
                    }
                    return;
                }

                auto result = decoder.process(frame);
                if (result.decoded) {
                    eyetoy::log(eyetoy::LogLevel::Info,
                                "Frame " + std::to_string(result.index) +
                                    " decoded as " + result.format);
                    if (options.preview) {
                        cv::imshow("Sony PS2 EyeToy", result.bgr);
                        const int key = cv::waitKey(1);
                        if (key == 27 || key == 'q' || key == 'Q') {
                            g_stopRequested.store(true,
                                                  std::memory_order_relaxed);
                        }
                    }
                }
            });

        try {
            stream.run(g_stopRequested);
        } catch (...) {
            stopCameraStreaming();
            throw;
        }
        stopCameraStreaming();
        if (!streamFatalError.empty()) {
            throw std::runtime_error(streamFatalError);
        }
        return 0;
    } catch (const std::exception& ex) {
        eyetoy::log(eyetoy::LogLevel::Error, ex.what());
        return 1;
    }
}
