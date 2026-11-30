add_library(risk_core STATIC
    src/map.cpp
    src/resolve.cpp
    src/rules.cpp
)

target_include_directories(risk_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(risk_core PUBLIC cxx_std_17)

if(MSVC)
    target_compile_options(risk_core PRIVATE /W4 /utf-8)
else()
    target_compile_options(risk_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(RISK_BUILD_TESTS)
    add_subdirectory(tests)
endif()
