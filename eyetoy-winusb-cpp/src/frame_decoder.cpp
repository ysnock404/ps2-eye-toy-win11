#include "eyetoy/frame_decoder.hpp"

#include <algorithm>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <utility>

#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>

#include "eyetoy/logging.hpp"

namespace eyetoy {

namespace {

std::string frameStem(uint64_t index) {
    std::ostringstream out;
    out << "frame_" << std::setw(6) << std::setfill('0') << index;
    return out.str();
}

uint8_t clampToByte(int value) {
    return static_cast<uint8_t>(std::clamp(value, 0, 255));
}

cv::Vec3b yuvToBgr(uint8_t y, uint8_t u, uint8_t v) {
    const int c = static_cast<int>(y) - 16;
    const int d = static_cast<int>(u) - 128;
    const int e = static_cast<int>(v) - 128;

    const int r = (298 * c + 409 * e + 128) >> 8;
    const int g = (298 * c - 100 * d - 208 * e + 128) >> 8;
    const int b = (298 * c + 516 * d + 128) >> 8;
    return cv::Vec3b(clampToByte(b), clampToByte(g), clampToByte(r));
}

} // namespace

FrameDecoder::FrameDecoder(FrameDecoderOptions options)
    : options_(std::move(options)) {
    std::filesystem::create_directories(options_.outputDirectory);
}

FrameDecoderResult FrameDecoder::process(const CapturedFrame& frame) {
    FrameDecoderResult result;
    result.index = frame.index;

    const std::string stem = frameStem(frame.index);

    if (options_.saveRaw) {
        result.rawPath = saveBytes(options_.outputDirectory / "raw",
                                   stem, ".ov519", frame.rawOv519);
    }

    if (options_.savePayload) {
        result.payloadPath = saveBytes(options_.outputDirectory / "payload",
                                       stem, ".ipu", frame.payload);
    }

    if (frame.initialWithoutData || frame.payload.empty()) {
        result.format = "empty/initial";
        log(LogLevel::Debug,
            "Frame " + std::to_string(frame.index) +
                " has no decodable payload");
        return result;
    }

    std::string format;
    if (auto decoded = tryDecodeJpeg(frame.payload, format)) {
        result.decoded = true;
        result.format = format;
        result.bgr = *decoded;
        return result;
    }

    if (auto decoded = tryDecodeRawYuv422(frame.payload, format)) {
        result.decoded = true;
        result.format = format;
        result.bgr = *decoded;
        return result;
    }

    if (auto decoded = tryDecodeRawYuv411(frame.payload, format)) {
        result.decoded = true;
        result.format = format;
        result.bgr = *decoded;
        return result;
    }

    result.format = "unknown, likely PS2 IPU/MPEG-like payload";
    log(LogLevel::Info,
        "Frame " + std::to_string(frame.index) + " saved; OpenCV could not "
        "decode payload size " + std::to_string(frame.payload.size()));
    return result;
}

std::optional<cv::Mat> FrameDecoder::tryDecodeJpeg(
    const std::vector<uint8_t>& payload,
    std::string& format) const {
    const std::array<uint8_t, 2> soiPattern{0xff, 0xd8};
    const std::array<uint8_t, 2> eoiPattern{0xff, 0xd9};
    const auto soi = std::search(payload.begin(), payload.end(),
                                 soiPattern.begin(), soiPattern.end());
    if (soi == payload.end()) {
        return std::nullopt;
    }

    const auto eoi = std::search(soi, payload.end(),
                                 eoiPattern.begin(), eoiPattern.end());
    if (eoi == payload.end()) {
        return std::nullopt;
    }

    std::vector<uint8_t> jpeg(soi, eoi + 2);
    cv::Mat encoded(1, static_cast<int>(jpeg.size()), CV_8UC1, jpeg.data());
    cv::Mat decoded = cv::imdecode(encoded, cv::IMREAD_COLOR);
    if (decoded.empty()) {
        return std::nullopt;
    }

    format = "JPEG";
    return decoded;
}

std::optional<cv::Mat> FrameDecoder::tryDecodeRawYuv422(
    const std::vector<uint8_t>& payload,
    std::string& format) const {
    const size_t expected = static_cast<size_t>(options_.width) *
                            static_cast<size_t>(options_.height) * 2;
    if (payload.size() != expected) {
        return std::nullopt;
    }

    cv::Mat yuyv(options_.height, options_.width, CV_8UC2,
                 const_cast<uint8_t*>(payload.data()));
    cv::Mat bgr;
    cv::cvtColor(yuyv, bgr, cv::COLOR_YUV2BGR_YUY2);
    format = "raw YUY2/YUV422";
    return bgr;
}

std::optional<cv::Mat> FrameDecoder::tryDecodeRawYuv411(
    const std::vector<uint8_t>& payload,
    std::string& format) const {
    if (options_.width % 4 != 0) {
        return std::nullopt;
    }

    const size_t expected = static_cast<size_t>(options_.width) *
                            static_cast<size_t>(options_.height) * 3 / 2;
    if (payload.size() != expected) {
        return std::nullopt;
    }

    cv::Mat bgr(options_.height, options_.width, CV_8UC3);
    size_t offset = 0;
    for (int y = 0; y < options_.height; ++y) {
        for (int x = 0; x < options_.width; x += 4) {
            if (offset + 6 > payload.size()) {
                return std::nullopt;
            }

            const uint8_t u = payload[offset + 0];
            const uint8_t y0 = payload[offset + 1];
            const uint8_t y1 = payload[offset + 2];
            const uint8_t v = payload[offset + 3];
            const uint8_t y2 = payload[offset + 4];
            const uint8_t y3 = payload[offset + 5];
            offset += 6;

            bgr.at<cv::Vec3b>(y, x + 0) = yuvToBgr(y0, u, v);
            bgr.at<cv::Vec3b>(y, x + 1) = yuvToBgr(y1, u, v);
            bgr.at<cv::Vec3b>(y, x + 2) = yuvToBgr(y2, u, v);
            bgr.at<cv::Vec3b>(y, x + 3) = yuvToBgr(y3, u, v);
        }
    }

    format = "raw UYYVYY/YUV411 best effort";
    return bgr;
}

std::filesystem::path FrameDecoder::saveBytes(
    const std::filesystem::path& directory,
    const std::string& stem,
    const std::string& extension,
    const std::vector<uint8_t>& bytes) const {
    std::filesystem::create_directories(directory);
    const auto path = directory / (stem + extension);

    std::ofstream file(path, std::ios::binary);
    if (!file) {
        throw std::runtime_error("Unable to open " + path.string() +
                                 " for writing");
    }
    file.write(reinterpret_cast<const char*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));

    log(LogLevel::Debug,
        "Saved " + std::to_string(bytes.size()) + " bytes to " +
            path.string());
    return path;
}

} // namespace eyetoy
