include_guard(GLOBAL)

# Vendored headers win: the project builds offline out of the box.
# Put doctest.h and json.hpp into third_party/ to stay offline on a clean machine.
set(RISK_THIRD_PARTY_DIR "${CMAKE_CURRENT_LIST_DIR}/../third_party")

if(EXISTS "${RISK_THIRD_PARTY_DIR}/doctest/doctest.h")
    add_library(risk_doctest INTERFACE)
    target_include_directories(risk_doctest INTERFACE "${RISK_THIRD_PARTY_DIR}")
    add_library(doctest::doctest ALIAS risk_doctest)
    message(STATUS "doctest: vendored header")
else()
    include(FetchContent)
    FetchContent_Declare(doctest
        GIT_REPOSITORY https://github.com/doctest/doctest.git
        GIT_TAG v2.4.11
    )
    FetchContent_MakeAvailable(doctest)
    message(STATUS "doctest: fetched from GitHub")
endif()

if(EXISTS "${RISK_THIRD_PARTY_DIR}/nlohmann/json.hpp")
    add_library(risk_json INTERFACE)
    target_include_directories(risk_json INTERFACE "${RISK_THIRD_PARTY_DIR}")
    add_library(nlohmann_json::nlohmann_json ALIAS risk_json)
    message(STATUS "nlohmann/json: vendored header")
else()
    include(FetchContent)
    FetchContent_Declare(nlohmann_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG v3.11.3
    )
    FetchContent_MakeAvailable(nlohmann_json)
    message(STATUS "nlohmann/json: fetched from GitHub")
endif()

if(EXISTS "${RISK_THIRD_PARTY_DIR}/asio/include/asio.hpp")
    add_library(risk_asio INTERFACE)
    target_include_directories(risk_asio INTERFACE "${RISK_THIRD_PARTY_DIR}/asio/include")
    target_compile_definitions(risk_asio INTERFACE ASIO_STANDALONE)
    message(STATUS "asio: vendored headers")
else()
    include(FetchContent)
    FetchContent_Declare(asio
        GIT_REPOSITORY https://github.com/chriskohlhoff/asio.git
        GIT_TAG asio-1-30-2
    )
    FetchContent_MakeAvailable(asio)
    add_library(risk_asio INTERFACE)
    target_include_directories(risk_asio INTERFACE "${asio_SOURCE_DIR}/asio/include")
    target_compile_definitions(risk_asio INTERFACE ASIO_STANDALONE)
    message(STATUS "asio: fetched from GitHub")
endif()

if(WIN32)
    target_compile_definitions(risk_asio INTERFACE _WIN32_WINNT=0x0601)
    target_link_libraries(risk_asio INTERFACE ws2_32 mswsock)
endif()

find_package(Threads REQUIRED)
target_link_libraries(risk_asio INTERFACE Threads::Threads)

