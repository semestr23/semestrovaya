add_executable(risk_core_tests
    main.cpp
    test_map.cpp
    test_orders.cpp
    test_resolve.cpp
    test_rules.cpp
)

target_link_libraries(risk_core_tests PRIVATE risk_core doctest::doctest)

if(MSVC)
    target_compile_options(risk_core_tests PRIVATE /utf-8)
endif()

add_test(NAME core_tests COMMAND risk_core_tests)
