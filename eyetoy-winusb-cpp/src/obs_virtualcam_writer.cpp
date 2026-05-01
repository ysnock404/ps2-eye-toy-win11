#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <fcntl.h>
#include <io.h>

namespace {

constexpr wchar_t kDefaultVideoMappingName[] = L"PS2EyeToyCamVideo";
constexpr uint32_t kFrameHeaderSize = 32;

enum QueueState : uint32_t {
    SharedQueueInvalid = 0,
    SharedQueueStarting = 1,
    SharedQueueReady = 2,
    SharedQueueStopping = 3,
};

struct QueueHeader {
    volatile uint32_t writeIdx;
    volatile uint32_t readIdx;
    volatile uint32_t state;
    uint32_t offsets[3];
    uint32_t type;
    uint32_t cx;
    uint32_t cy;
    uint64_t interval;
    uint32_t reserved[8];
};

uint32_t align32(uint32_t value) {
    return (value + 31U) & ~31U;
}

uint32_t parseU32(const std::string& value, const char* name) {
    char* end = nullptr;
    const unsigned long parsed = std::strtoul(value.c_str(), &end, 10);
    if (end == value.c_str() || *end != '\0' || parsed == 0 ||
        parsed > UINT32_MAX) {
        throw std::invalid_argument(std::string("invalid ") + name + ": " +
                                    value);
    }
    return static_cast<uint32_t>(parsed);
}

bool readExact(FILE* file, uint8_t* data, size_t size) {
    size_t read = 0;
    while (read < size) {
        const size_t n = std::fread(data + read, 1, size - read, file);
        if (n == 0) {
            return false;
        }
        read += n;
    }
    return true;
}

class ObsVirtualCamQueue {
public:
    ObsVirtualCamQueue(std::wstring mappingName,
                       uint32_t width,
                       uint32_t height,
                       uint64_t interval)
        : frameSize_(width * height * 3U / 2U),
          ySize_(width * height),
          mappingName_(std::move(mappingName)) {
        uint32_t size = align32(static_cast<uint32_t>(sizeof(QueueHeader)));
        for (uint32_t& offset : offsets_) {
            offset = size;
            size = align32(size + frameSize_ + kFrameHeaderSize);
        }

        HANDLE existing =
            OpenFileMappingW(FILE_MAP_READ, FALSE, mappingName_.c_str());
        if (existing != nullptr) {
            CloseHandle(existing);
            throw std::runtime_error(
                "OBS Virtual Camera shared memory is already in use");
        }

        mapping_ = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr,
                                      PAGE_READWRITE, 0, size,
                                      mappingName_.c_str());
        if (mapping_ == nullptr) {
            throw std::runtime_error("failed to create OBS Virtual Camera "
                                     "shared memory");
        }

        view_ = static_cast<uint8_t*>(
            MapViewOfFile(mapping_, FILE_MAP_ALL_ACCESS, 0, 0, 0));
        if (view_ == nullptr) {
            CloseHandle(mapping_);
            mapping_ = nullptr;
            throw std::runtime_error("failed to map OBS Virtual Camera shared "
                                     "memory");
        }

        header_ = reinterpret_cast<QueueHeader*>(view_);
        std::memset(header_, 0, sizeof(*header_));
        header_->state = SharedQueueStarting;
        header_->cx = width;
        header_->cy = height;
        header_->interval = interval;
        for (size_t i = 0; i < 3; ++i) {
            header_->offsets[i] = offsets_[i];
        }
    }

    ~ObsVirtualCamQueue() {
        if (header_ != nullptr) {
            header_->state = SharedQueueStopping;
        }
        if (view_ != nullptr) {
            UnmapViewOfFile(view_);
        }
        if (mapping_ != nullptr) {
            CloseHandle(mapping_);
        }
    }

    void writeNv12(const uint8_t* frame, uint64_t timestamp) {
        const uint32_t inc = ++header_->writeIdx;
        const uint32_t idx = inc % 3U;
        uint8_t* slot = view_ + offsets_[idx] + kFrameHeaderSize;
        uint64_t* ts = reinterpret_cast<uint64_t*>(view_ + offsets_[idx]);

        *ts = timestamp;
        std::memcpy(slot, frame, ySize_);
        std::memcpy(slot + ySize_, frame + ySize_, frameSize_ - ySize_);

        header_->readIdx = inc;
        header_->state = SharedQueueReady;
    }

private:
    HANDLE mapping_ = nullptr;
    uint8_t* view_ = nullptr;
    QueueHeader* header_ = nullptr;
    uint32_t offsets_[3] = {};
    uint32_t frameSize_ = 0;
    uint32_t ySize_ = 0;
    std::wstring mappingName_;
};

void printUsage() {
    std::cout << "OBS Virtual Camera raw NV12 writer\n\n"
              << "Usage:\n"
              << "  obs_virtualcam_writer --width 640 --height 480 --fps 30\n"
              << "                        --mapping PS2EyeToyCamVideo\n\n"
              << "Reads raw NV12 frames from stdin and exposes them through "
                 "an OBS-compatible DirectShow virtual camera device.\n";
}

std::wstring widenAscii(const std::string& value) {
    return std::wstring(value.begin(), value.end());
}

} // namespace

int main(int argc, char** argv) {
    try {
        uint32_t width = 640;
        uint32_t height = 480;
        uint32_t fps = 30;
        std::wstring mappingName = kDefaultVideoMappingName;

        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            auto value = [&](const char* name) -> std::string {
                if (i + 1 >= argc) {
                    throw std::invalid_argument(std::string(name) +
                                                " requires a value");
                }
                return argv[++i];
            };

            if (arg == "--width") {
                width = parseU32(value("--width"), "width");
            } else if (arg == "--height") {
                height = parseU32(value("--height"), "height");
            } else if (arg == "--fps") {
                fps = parseU32(value("--fps"), "fps");
            } else if (arg == "--mapping") {
                mappingName = widenAscii(value("--mapping"));
            } else if (arg == "--help" || arg == "-h") {
                printUsage();
                return 0;
            } else {
                throw std::invalid_argument("unknown option: " + arg);
            }
        }

        _setmode(_fileno(stdin), _O_BINARY);
        _setmode(_fileno(stdout), _O_BINARY);

        const uint64_t interval = 10000000ULL / fps;
        const size_t frameSize =
            static_cast<size_t>(width) * static_cast<size_t>(height) * 3U / 2U;
        std::vector<uint8_t> frame(frameSize);

        ObsVirtualCamQueue queue(std::move(mappingName), width, height,
                                 interval);
        uint64_t frameIndex = 0;
        while (readExact(stdin, frame.data(), frame.size())) {
            queue.writeNv12(frame.data(), frameIndex * interval);
            ++frameIndex;
        }

        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "obs_virtualcam_writer: " << ex.what() << '\n';
        return 1;
    }
}
