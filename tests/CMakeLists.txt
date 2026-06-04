include(GoogleTest)

add_executable(cxarb_tests
    smoke_test.cpp
    replay/udp_extract_test.cpp
    replay/pcap_reader_test.cpp
)

target_link_libraries(cxarb_tests
    PRIVATE
        cxarb::cxarb
        GTest::gtest_main
)

target_include_directories(cxarb_tests PRIVATE ${CMAKE_SOURCE_DIR}/include)

if(CXARB_LIBPCAP_FOUND)
    target_include_directories(cxarb_tests PRIVATE ${LIBPCAP_INCLUDE_DIRS})
    target_link_libraries(cxarb_tests PRIVATE ${LIBPCAP_LIBRARIES})
endif()

gtest_discover_tests(cxarb_tests)
