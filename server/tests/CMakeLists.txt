add_executable(risk_server_tests
    main.cpp
    test_frame_parser.cpp
    test_protocol.cpp
    test_rooms.cpp
    test_session_registry.cpp
    test_rate_limiter.cpp
)

target_link_libraries(risk_server_tests PRIVATE risk_net doctest::doctest)

if(MSVC)
    target_compile_options(risk_server_tests PRIVATE /utf-8)
endif()

add_test(NAME server_tests COMMAND risk_server_tests)
