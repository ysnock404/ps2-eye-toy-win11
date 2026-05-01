#pragma once

#include <atomic>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

namespace eyetoy {

enum class LogLevel : int {
    Error = 0,
    Warning = 1,
    Info = 2,
    Debug = 3,
    Trace = 4,
};

inline std::atomic<int> g_logLevel{static_cast<int>(LogLevel::Info)};
inline std::mutex g_logMutex;

inline void setLogLevel(LogLevel level) {
    g_logLevel.store(static_cast<int>(level), std::memory_order_relaxed);
}

inline bool shouldLog(LogLevel level) {
    return static_cast<int>(level) <= g_logLevel.load(std::memory_order_relaxed);
}

inline const char* logLevelName(LogLevel level) {
    switch (level) {
    case LogLevel::Error:
        return "error";
    case LogLevel::Warning:
        return "warn ";
    case LogLevel::Info:
        return "info ";
    case LogLevel::Debug:
        return "debug";
    case LogLevel::Trace:
        return "trace";
    }
    return "log  ";
}

inline std::string nowTimestamp() {
    using clock = std::chrono::system_clock;
    const auto now = clock::now();
    const auto nowTime = clock::to_time_t(now);
    const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(
        now.time_since_epoch()) % 1000;

    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &nowTime);
#else
    localtime_r(&nowTime, &tm);
#endif

    std::ostringstream out;
    out << std::put_time(&tm, "%H:%M:%S") << '.'
        << std::setw(3) << std::setfill('0') << millis.count();
    return out.str();
}

inline void log(LogLevel level, const std::string& message) {
    if (!shouldLog(level)) {
        return;
    }

    std::lock_guard<std::mutex> lock(g_logMutex);
    std::cerr << nowTimestamp() << " [" << logLevelName(level) << "] "
              << message << '\n';
}

inline std::string hexByte(uint8_t value) {
    std::ostringstream out;
    out << "0x" << std::hex << std::uppercase << std::setw(2)
        << std::setfill('0') << static_cast<int>(value);
    return out.str();
}

inline std::string hexWord(uint16_t value) {
    std::ostringstream out;
    out << "0x" << std::hex << std::uppercase << std::setw(4)
        << std::setfill('0') << static_cast<int>(value);
    return out.str();
}

inline std::string bytesToHex(const uint8_t* data,
                              size_t size,
                              size_t maxBytes = 64) {
    std::ostringstream out;
    const size_t count = std::min(size, maxBytes);
    for (size_t i = 0; i < count; ++i) {
        if (i != 0) {
            out << ' ';
        }
        out << std::hex << std::uppercase << std::setw(2)
            << std::setfill('0') << static_cast<int>(data[i]);
    }
    if (size > maxBytes) {
        out << " ... (" << std::dec << size << " bytes)";
    }
    return out.str();
}

inline std::string bytesToHex(const std::vector<uint8_t>& bytes,
                              size_t maxBytes = 64) {
    return bytesToHex(bytes.data(), bytes.size(), maxBytes);
}

} // namespace eyetoy
