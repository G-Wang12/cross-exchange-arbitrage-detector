# Core library — components are added incrementally (Steps 1–6).

set(CXARB_CORE_SOURCES
    replay/udp_extract.cpp
    replay/pcap_reader.cpp
    parser/iex_deep_placeholder.cpp
    concurrency/spsc_placeholder.cpp
    orderbook/l2_book_placeholder.cpp
    arbitrage/detector_placeholder.cpp
    telemetry/metrics_placeholder.cpp
)

add_library(cxarb STATIC ${CXARB_CORE_SOURCES})
add_library(cxarb::cxarb ALIAS cxarb)

target_include_directories(cxarb
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(cxarb PUBLIC cxx_std_20)

if(CXARB_LIBPCAP_FOUND)
    target_compile_definitions(cxarb PUBLIC CXARB_HAS_LIBPCAP=1)
    target_include_directories(cxarb PRIVATE ${LIBPCAP_INCLUDE_DIRS})
    target_link_libraries(cxarb PRIVATE ${LIBPCAP_LIBRARIES})
endif()

if(CXARB_FTXUI_FOUND)
    target_compile_definitions(cxarb PUBLIC CXARB_HAS_FTXUI=1)
    target_link_libraries(cxarb PRIVATE ftxui::screen ftxui::dom ftxui::component)
endif()

# Simulator binary (pcap replay entrypoint — wired in Step 1)
add_executable(cxarb_sim main.cpp)
target_link_libraries(cxarb_sim PRIVATE cxarb::cxarb)

if(CXARB_FTXUI_FOUND)
    add_executable(cxarb_tui ui/tui_placeholder.cpp)
    target_link_libraries(cxarb_tui PRIVATE cxarb::cxarb)
endif()
