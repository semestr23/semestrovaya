#include "server/log.h"

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace server {
namespace {

std::string timestamp() {
    const auto now = std::chrono::system_clock::now();
    const std::time_t seconds = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &seconds);
#else
    localtime_r(&seconds, &local);
#endif
    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S");
    return out.str();
}

const char* levelName(LogLevel level) {
    switch (level) {
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warning: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "INFO";
}

}  // namespace

Logger::Logger(std::string filePath) : filePath_(std::move(filePath)) {
    file_.open(filePath_, std::ios::app);
    if (!file_.is_open()) {
        std::cerr << "warning: cannot open log file " << filePath_ << "\n";
    }
}

void Logger::log(LogLevel level, const std::string& room, const std::string& player,
                 const std::string& message) {
    std::ostringstream line;
    line << timestamp() << " " << levelName(level) << ' ';
    if (!room.empty()) {
        line << '[' << room << "] ";
    }
    if (!player.empty()) {
        line << '[' << player << "] ";
    }
    line << message;

    std::cout << line.str() << '\n';
    if (file_.is_open()) {
        file_ << line.str() << '\n';
        file_.flush();
    }
}

void Logger::info(const std::string& room, const std::string& player, const std::string& message) {
    log(LogLevel::Info, room, player, message);
}

void Logger::warn(const std::string& room, const std::string& player, const std::string& message) {
    log(LogLevel::Warning, room, player, message);
}

void Logger::error(const std::string& room, const std::string& player, const std::string& message) {
    log(LogLevel::Error, room, player, message);
}

}  // namespace server
