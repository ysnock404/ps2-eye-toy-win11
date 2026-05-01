#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include <opencv2/core.hpp>

namespace eyetoy {

struct CapturedFrame {
    uint64_t index = 0;
    std::vector<uint8_t> rawOv519;
    std::vector<uint8_t> payload;
    std::array<uint8_t, 16> sofHeader{};
    std::array<uint8_t, 16> eofHeader{};
    bool hasSof = false;
    bool hasEof = false;
    bool initialWithoutData = false;
    uint32_t eofPayloadBytes = 0;
};

struct FrameDecoderOptions {
    int width = 320;
    int height = 240;
    std::filesystem::path outputDirectory = "dumps";
    bool saveRaw = true;
    bool savePayload = true;
};

struct FrameDecoderResult {
    uint64_t index = 0;
    bool decoded = false;
    std::string format;
    std::filesystem::path rawPath;
    std::filesystem::path payloadPath;
    cv::Mat bgr;
};

class FrameDecoder {
public:
    explicit FrameDecoder(FrameDecoderOptions options);

    FrameDecoderResult process(const CapturedFrame& frame);

private:
    std::optional<cv::Mat> tryDecodeJpeg(const std::vector<uint8_t>& payload,
                                         std::string& format) const;
    std::optional<cv::Mat> tryDecodeRawYuv422(const std::vector<uint8_t>& payload,
                                              std::string& format) const;
    std::optional<cv::Mat> tryDecodeRawYuv411(const std::vector<uint8_t>& payload,
                                              std::string& format) const;

    std::filesystem::path saveBytes(const std::filesystem::path& directory,
                                    const std::string& stem,
                                    const std::string& extension,
                                    const std::vector<uint8_t>& bytes) const;

    FrameDecoderOptions options_;
};

} // namespace eyetoy
