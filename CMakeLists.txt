cmake_minimum_required(VERSION 3.20)

project(ELSO_Emergency_Logistics_and_Supply_Optimization_Engine
    VERSION 1.0.2
    DESCRIPTION "Emergency logistics and supply optimization engine"
    LANGUAGES CXX
)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(elso_core
    src/csv.cpp
    src/engine.cpp
)
target_include_directories(elso_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_executable(elso main.cpp)
target_link_libraries(elso PRIVATE elso_core)
target_compile_definitions(elso PRIVATE ELSO_VERSION="${PROJECT_VERSION}")

if(MSVC)
    target_compile_options(elso_core PRIVATE /W4 /permissive-)
    target_compile_options(elso PRIVATE /W4 /permissive-)
else()
    target_compile_options(elso_core PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    target_compile_options(elso PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

if(BUILD_TESTING)
    add_executable(elso_engine_tests tests/test_engine.cpp)
    target_link_libraries(elso_engine_tests PRIVATE elso_core)
    if(MSVC)
        target_compile_options(elso_engine_tests PRIVATE /W4 /permissive-)
    else()
        target_compile_options(elso_engine_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
    add_test(NAME engine_unit_tests COMMAND elso_engine_tests)
    add_test(NAME cli_help COMMAND elso --help)
    add_test(NAME cli_version COMMAND elso --version)
    set_tests_properties(cli_version PROPERTIES PASS_REGULAR_EXPRESSION "elso 1.0.2")
    add_test(NAME cli_missing_required_arguments COMMAND elso)
    set_tests_properties(cli_missing_required_arguments PROPERTIES WILL_FAIL TRUE)
    add_test(NAME cli_sample_run
        COMMAND elso
            --supplies "${CMAKE_CURRENT_SOURCE_DIR}/examples/supplies.csv"
            --demands "${CMAKE_CURRENT_SOURCE_DIR}/examples/demands.csv"
            --output "${CMAKE_CURRENT_BINARY_DIR}/test-output"
    )

    find_package(Python3 COMPONENTS Interpreter QUIET)
    if(Python3_Interpreter_FOUND)
        add_test(NAME python_validator_tests
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s tests -p test_validate_data.py
        )
        add_test(NAME python_summary_tests
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover -s tests -p test_summary.py
        )
        add_test(NAME sample_summary_json
            COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_summary.py"
                "${CMAKE_CURRENT_BINARY_DIR}/test-output/summary.json"
        )
        set_tests_properties(python_validator_tests python_summary_tests PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        )
        set_tests_properties(sample_summary_json PROPERTIES
            DEPENDS cli_sample_run
        )
    endif()
endif()

install(TARGETS elso RUNTIME DESTINATION bin)
