#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

namespace eyetoy {

class IpuMpegConverter {
public:
    explicit IpuMpegConverter(std::filesystem::path tempDirectory);

    std::optional<std::vector<uint8_t>> convert(const std::vector<uint8_t>& ipu,
                                                uint64_t frameIndex);

private:
    std::filesystem::path tempDirectory_;
    std::filesystem::path inputPath_;
    std::filesystem::path outputPath_;
};

} // namespace eyetoy
