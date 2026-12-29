cmake_minimum_required(VERSION 3.20)
project(nanai_qtgaka VERSION 0.1.0 LANGUAGES C)

option(NANAI_QTGAKA_BUILD_TESTS "Build host SIL unit tests" ON)
option(NANAI_QTGAKA_BUILD_QT_ADAPTER "Build thin Qt 6 adapter (requires Qt6)" OFF)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

function(nqg_apply_strict_c_flags target_name)
    if(MSVC AND NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
        target_compile_options(${target_name} PRIVATE /W4 /WX)
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Werror
            -Wpedantic
            -Wconversion
            -Wsign-conversion
            -Wshadow
            -Wstrict-prototypes
            -Wmissing-prototypes
            -Wcast-qual
            -Wundef
            -Wswitch-enum
        )
    endif()
endfunction()

add_library(nanai_qtgaka_core STATIC
    src/core/core.c
    src/core/sakurascript.c
)
target_include_directories(nanai_qtgaka_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)
nqg_apply_strict_c_flags(nanai_qtgaka_core)

add_library(nanai_qtgaka_shiori_min STATIC
    src/shiori_min/shiori_min.c
)
target_include_directories(nanai_qtgaka_shiori_min
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)
target_link_libraries(nanai_qtgaka_shiori_min PUBLIC nanai_qtgaka_core)
nqg_apply_strict_c_flags(nanai_qtgaka_shiori_min)

if(NANAI_QTGAKA_BUILD_TESTS)
    enable_testing()

    add_executable(test_fsm tests/test_fsm.c)
    target_link_libraries(test_fsm PRIVATE nanai_qtgaka_core nanai_qtgaka_shiori_min)
    nqg_apply_strict_c_flags(test_fsm)
    add_test(NAME test_fsm COMMAND test_fsm)

    add_executable(test_sakurascript tests/test_sakurascript.c)
    target_link_libraries(test_sakurascript PRIVATE nanai_qtgaka_core nanai_qtgaka_shiori_min)
    nqg_apply_strict_c_flags(test_sakurascript)
    add_test(NAME test_sakurascript COMMAND test_sakurascript)

    add_executable(test_wcet_budget tests/test_wcet_budget.c)
    target_link_libraries(test_wcet_budget PRIVATE nanai_qtgaka_core nanai_qtgaka_shiori_min)
    nqg_apply_strict_c_flags(test_wcet_budget)
    add_test(NAME test_wcet_budget COMMAND test_wcet_budget)
endif()

if(NANAI_QTGAKA_BUILD_QT_ADAPTER)
    enable_language(CXX)
    set(CMAKE_CXX_STANDARD 17)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_AUTOMOC ON)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)

    add_executable(nanai_qtgaka_qt
        src/qt_adapter/main.cpp
    )
    set_target_properties(nanai_qtgaka_qt PROPERTIES
        WIN32_EXECUTABLE TRUE
    )
    target_link_libraries(nanai_qtgaka_qt PRIVATE
        nanai_qtgaka_core
        nanai_qtgaka_shiori_min
        Qt6::Widgets
    )
endif()
