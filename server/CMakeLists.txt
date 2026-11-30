add_library(risk_net STATIC
    src/protocol.cpp
    src/frame_parser.cpp
    src/rate_limiter.cpp
    src/log.cpp
    src/session_registry.cpp
    src/room.cpp
    src/room_manager.cpp
    src/connection.cpp
    src/server.cpp
)

target_include_directories(risk_net PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(risk_net PUBLIC risk_core nlohmann_json::nlohmann_json risk_asio)
target_compile_features(risk_net PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(risk_net PRIVATE /W4 /utf-8)
else()
    target_compile_options(risk_net PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(risk_server src/main.cpp)
target_link_libraries(risk_server PRIVATE risk_net)
if(MSVC)
    target_compile_options(risk_server PRIVATE /utf-8)
endif()

if(RISK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
