#include "eyetoy/mpeg_ts_streamer.hpp"

#include <stdexcept>
#include <string>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace eyetoy {

namespace {

std::string quote(const std::string& value) {
    std::string escaped;
    escaped.reserve(value.size() + 2);
    escaped.push_back('"');
    for (char ch : value) {
        if (ch == '"') {
            escaped += "\\\"";
        } else {
            escaped.push_back(ch);
        }
    }
    escaped.push_back('"');
    return escaped;
}

} // namespace

MpegTsStreamer::MpegTsStreamer(MpegTsStreamerOptions options) {
    if (options.ffmpegPath.empty()) {
        throw std::invalid_argument("ffmpeg path is required for MPEG-TS output");
    }
    if (options.fps <= 0) {
        throw std::invalid_argument("stream fps must be positive");
    }
    if ((options.outputWidth <= 0) != (options.outputHeight <= 0)) {
        throw std::invalid_argument(
            "output width and height must be set together");
    }

    std::string videoFilter;
    if (options.outputWidth > 0 && options.outputHeight > 0) {
        videoFilter = " -vf scale=" + std::to_string(options.outputWidth) +
                      ":" + std::to_string(options.outputHeight) +
                      ":flags=bicubic";
    }

    const std::string command =
        "call " + quote(options.ffmpegPath.string()) +
        " -hide_banner -loglevel error"
        " -fflags +genpts -f mpegvideo -r " +
        std::to_string(options.fps) +
        " -i pipe:0" + videoFilter + " -an -c:v mpeg2video -r " +
        std::to_string(options.fps) +
        " -q:v 5 -f mpegts " + quote(options.outputUrl);

#ifdef _WIN32
    pipe_ = _popen(command.c_str(), "wb");
    if (pipe_ != nullptr) {
        _setmode(_fileno(pipe_), _O_BINARY);
    }
#else
    pipe_ = popen(command.c_str(), "w");
#endif

    if (pipe_ == nullptr) {
        throw std::runtime_error("failed to start ffmpeg MPEG-TS streamer");
    }
}

MpegTsStreamer::~MpegTsStreamer() {
    if (pipe_ != nullptr) {
        fflush(pipe_);
#ifdef _WIN32
        _pclose(pipe_);
#else
        pclose(pipe_);
#endif
        pipe_ = nullptr;
    }
}

void MpegTsStreamer::write(const std::vector<uint8_t>& mpegFrame) {
    if (pipe_ == nullptr || mpegFrame.empty()) {
        return;
    }
    const size_t written =
        fwrite(mpegFrame.data(), 1, mpegFrame.size(), pipe_);
    if (written != mpegFrame.size()) {
        throw std::runtime_error("failed to write MPEG frame to ffmpeg");
    }
    fflush(pipe_);
}

} // namespace eyetoy
