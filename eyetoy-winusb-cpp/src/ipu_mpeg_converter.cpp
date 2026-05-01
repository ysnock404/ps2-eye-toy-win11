#include "eyetoy/ipu_mpeg_converter.hpp"

#include <array>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <string>

#include "eyetoy/logging.hpp"

namespace legacy_ipu_decoder {
struct ExitSignal {
    int code = 0;
};

[[noreturn]] void exitReplacement(int code) {
    throw ExitSignal{code};
}
} // namespace legacy_ipu_decoder

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define main legacy_ipu_decoder_main
#define close legacy_ipu_decoder_close
#define exit(code) legacy_ipu_decoder::exitReplacement(code)
#define printf(...) ((int)0)
#define fprintf(...) ((int)0)
#include "../third_party/ipudecoder/IPUDecoder.cpp"
#undef fprintf
#undef printf
#undef exit
#undef close
#undef main

namespace eyetoy {

namespace {

std::optional<size_t> findIpuHeader(const std::vector<uint8_t>& ipu) {
    if (ipu.size() < 16) {
        return std::nullopt;
    }

    for (size_t i = 0; i + 15 < ipu.size(); ++i) {
        if (ipu[i] == 'i' && ipu[i + 1] == 'p' && ipu[i + 2] == 'u' &&
            ipu[i + 3] == 'm' && ipu[i + 4] == 0x00 &&
            ipu[i + 5] == 0x00 && ipu[i + 6] == 0x00 &&
            ipu[i + 7] == 0x00 && ipu[i + 12] == 0x01 &&
            ipu[i + 13] == 0x00 && ipu[i + 14] == 0x00 &&
            ipu[i + 15] == 0x00) {
            const uint16_t width =
                static_cast<uint16_t>(ipu[i + 8] | (ipu[i + 9] << 8));
            const uint16_t height =
                static_cast<uint16_t>(ipu[i + 10] | (ipu[i + 11] << 8));
            if ((width == 320 && height == 240) ||
                (width == 640 && height == 480)) {
                return i;
            }
        }
    }
    return std::nullopt;
}

void resetLegacyDecoderState() {
    wdPtr = kWdPtrStart;
    wdIndex = 0;
    numInBuf = 0;
    infile = nullptr;
    outfile = BitsOut{};
    isempty = 1;
}

std::vector<uint8_t> readAllBytes(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        return {};
    }
    return std::vector<uint8_t>(std::istreambuf_iterator<char>(file),
                                std::istreambuf_iterator<char>());
}

bool hasMpegSlice(const std::vector<uint8_t>& bytes) {
    for (size_t i = 0; i + 3 < bytes.size(); ++i) {
        if (bytes[i] == 0x00 && bytes[i + 1] == 0x00 &&
            bytes[i + 2] == 0x01 && bytes[i + 3] >= 0x01 &&
            bytes[i + 3] <= 0xaf) {
            return true;
        }
    }
    return false;
}

} // namespace

IpuMpegConverter::IpuMpegConverter(std::filesystem::path tempDirectory)
    : tempDirectory_(std::move(tempDirectory)),
      inputPath_(tempDirectory_ / "frame.ipu"),
      outputPath_(tempDirectory_ / "frame.m2v") {
    std::filesystem::create_directories(tempDirectory_);
}

std::optional<std::vector<uint8_t>> IpuMpegConverter::convert(
    const std::vector<uint8_t>& ipu,
    uint64_t frameIndex) {
    const auto headerOffset = findIpuHeader(ipu);
    if (!headerOffset) {
        log(LogLevel::Debug,
            "IPU frame " + std::to_string(frameIndex) +
                " skipped; no ipum header near payload start, size " +
                std::to_string(ipu.size()));
        return std::nullopt;
    }
    if (*headerOffset != 0) {
        log(LogLevel::Debug,
            "IPU frame " + std::to_string(frameIndex) +
                " resynced at payload offset " +
                std::to_string(*headerOffset));
    }

    {
        std::ofstream input(inputPath_, std::ios::binary | std::ios::trunc);
        if (!input) {
            throw std::runtime_error("Unable to open temporary IPU input");
        }
        input.write(reinterpret_cast<const char*>(ipu.data() + *headerOffset),
                    static_cast<std::streamsize>(ipu.size() - *headerOffset));
    }

    std::string input = inputPath_.string();
    std::string output = outputPath_.string();

    for (char modeValue : {'0', '1'}) {
        std::error_code ignored;
        std::filesystem::remove(outputPath_, ignored);
        resetLegacyDecoderState();
        char mode[] = {modeValue, '\0'};

        try {
            convert_ipu(input.data(), output.data(), 0, mode);
        } catch (const legacy_ipu_decoder::ExitSignal& exit) {
            if (exit.code != 0) {
                continue;
            }
        }

        auto bytes = readAllBytes(outputPath_);
        if (!bytes.empty() && hasMpegSlice(bytes)) {
            if (modeValue != '0') {
                log(LogLevel::Debug,
                    "IPU decode used mode 1 for frame " +
                        std::to_string(frameIndex));
            }
            return bytes;
        }
    }

    log(LogLevel::Debug,
        "IPU decode skipped frame " + std::to_string(frameIndex));
    return std::nullopt;
}

} // namespace eyetoy
