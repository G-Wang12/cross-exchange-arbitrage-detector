cmake_minimum_required(VERSION 3.20)

project(
    cross-exchange-arbitrage-detector
    VERSION 0.1.0
    DESCRIPTION "Low-latency cross-exchange equity arbitrage detector (pcap replay)"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# --- Options ---
option(CXARB_BUILD_TESTS "Build GoogleTest unit tests" ON)
option(CXARB_BUILD_UI "Build FTXUI terminal UI (Step 6)" OFF)
option(CXARB_REQUIRE_LIBPCAP "Fail configuration if libpcap is missing" OFF)

# --- Compiler flags ---
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wpedantic)
    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        add_compile_options(-fno-omit-frame-pointer)
    endif()
elseif(MSVC)
    add_compile_options(/W4)
endif()

include(cmake/Dependencies.cmake)

add_subdirectory(src)

if(CXARB_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
