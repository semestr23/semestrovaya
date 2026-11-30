#pragma once

#include <fstream>
#include <string>

namespace server {

enum class LogLevel { Debug, Info, Warning, Error };

class Logger {
public:
    explicit Logger(std::string filePath);

    void log(LogLevel level, const std::string& room, const std::string& player,
             const std::string& message);
    void info(const std::string& room, const std::string& player, const std::string& message);
    void warn(const std::string& room, const std::string& player, const std::string& message);
    void error(const std::string& room, const std::string& player, const std::string& message);

private:
    std::string filePath_;
    std::ofstream file_;
};

}  // namespace server
