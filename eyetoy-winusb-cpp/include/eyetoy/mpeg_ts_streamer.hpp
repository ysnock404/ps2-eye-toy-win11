#pragma once

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace eyetoy {

struct MpegTsStreamerOptions {
    std::filesystem::path ffmpegPath;
    std::string outputUrl = "udp://127.0.0.1:5000?pkt_size=1316";
    int fps = 30;
    int outputWidth = 0;
    int outputHeight = 0;
};

class MpegTsStreamer {
public:
    explicit MpegTsStreamer(MpegTsStreamerOptions options);
    ~MpegTsStreamer();

    MpegTsStreamer(const MpegTsStreamer&) = delete;
    MpegTsStreamer& operator=(const MpegTsStreamer&) = delete;

    void write(const std::vector<uint8_t>& mpegFrame);

private:
    FILE* pipe_ = nullptr;
};

} // namespace eyetoy
