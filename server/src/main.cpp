#include <asio.hpp>

#include <csignal>
#include <cstdlib>
#include <iostream>
#include <string>

#include "server/server.h"

namespace {

void printUsage() {
    std::cout << "usage: risk_server [--port 5555] [--log server.log] "
                 "[--session-grace 120] [--room-idle 300]\n";
}

}  // namespace

int main(int argc, char** argv) {
    server::ServerConfig config;

    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];
        if (argument == "--port" && i + 1 < argc) {
            const int port = std::atoi(argv[++i]);
            if (port < 1 || port > 65535) {
                std::cerr << "invalid port: " << port << "\n";
                return 2;
            }
            config.port = static_cast<std::uint16_t>(port);
        } else if (argument == "--log" && i + 1 < argc) {
            config.logPath = argv[++i];
        } else if (argument == "--session-grace" && i + 1 < argc) {
            const int seconds = std::atoi(argv[++i]);
            if (seconds < 1 || seconds > 3600) {
                std::cerr << "invalid session grace: " << seconds << "\n";
                return 2;
            }
            config.sessionGrace = std::chrono::seconds(seconds);
        } else if (argument == "--room-idle" && i + 1 < argc) {
            const int seconds = std::atoi(argv[++i]);
            if (seconds < 1 || seconds > 3600) {
                std::cerr << "invalid room idle timeout: " << seconds << "\n";
                return 2;
            }
            config.roomIdleTimeout = std::chrono::seconds(seconds);
        } else if (argument == "--help" || argument == "-h") {
            printUsage();
            return 0;
        } else {
            std::cerr << "unknown argument: " << argument << "\n";
            printUsage();
            return 2;
        }
    }

    asio::io_context io;
    server::Server server(io, config);

    std::string error;
    if (!server.start(error)) {
        std::cerr << "server start failed: " << error << "\n";
        return 1;
    }

    asio::signal_set signals(io, SIGINT, SIGTERM);
    signals.async_wait([&server](const asio::error_code& ec, int) {
        if (!ec) {
            server.stop();
        }
    });

    io.run();
    std::cout << "server stopped\n";
    return 0;
}
