# Third-party and optional system dependencies.
# libpcap and FTXUI are wired here; implementations land in Steps 1 and 6.

include(FetchContent)

# --- GoogleTest (unit tests) ---
if(CXARB_BUILD_TESTS)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)

    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.15.2
    )
    FetchContent_MakeAvailable(googletest)
endif()

# --- libpcap (replay engine — Step 1) ---
find_package(PkgConfig QUIET)
if(PkgConfig_FOUND)
    pkg_check_modules(LIBPCAP QUIET libpcap)
endif()

if(NOT LIBPCAP_FOUND)
    find_path(LIBPCAP_INCLUDE_DIR NAMES pcap.h
        HINTS /opt/homebrew/include /usr/local/include)
    find_library(LIBPCAP_LIBRARY NAMES pcap
        HINTS /opt/homebrew/lib /usr/local/lib)
    if(LIBPCAP_INCLUDE_DIR AND LIBPCAP_LIBRARY)
        set(LIBPCAP_FOUND TRUE)
        set(LIBPCAP_INCLUDE_DIRS ${LIBPCAP_INCLUDE_DIR})
        set(LIBPCAP_LIBRARIES ${LIBPCAP_LIBRARY})
    endif()
endif()

if(LIBPCAP_FOUND)
    message(STATUS "libpcap: ${LIBPCAP_LIBRARIES}")
    set(CXARB_LIBPCAP_FOUND TRUE)
else()
    set(CXARB_LIBPCAP_FOUND FALSE)
    if(CXARB_REQUIRE_LIBPCAP)
        message(FATAL_ERROR "libpcap not found. Install libpcap (e.g. brew install libpcap) or disable CXARB_REQUIRE_LIBPCAP.")
    else()
        message(WARNING "libpcap not found — replay engine unavailable (brew install libpcap)")
    endif()
endif()

# --- FTXUI (TUI — Step 6) ---
if(CXARB_BUILD_UI)
    FetchContent_Declare(
        ftxui
        GIT_REPOSITORY https://github.com/ArthurSonzogni/FTXUI.git
        GIT_TAG v6.0.2
    )
    set(FTXUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_DOCS OFF CACHE BOOL "" FORCE)
    set(FTXUI_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(ftxui)
    set(CXARB_FTXUI_FOUND TRUE)
else()
    set(CXARB_FTXUI_FOUND FALSE)
    message(STATUS "FTXUI: skipped (enable with -DCXARB_BUILD_UI=ON in Step 6)")
endif()
