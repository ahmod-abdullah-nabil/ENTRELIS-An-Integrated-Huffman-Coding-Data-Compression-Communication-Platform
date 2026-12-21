add_executable(entrelis_core_tests
    FrequencyAnalyzerTests.cpp
    HuffmanTreeBuilderTests.cpp
    CanonicalCodeTests.cpp
    BitWriterTests.cpp
    BitReaderTests.cpp
    HuffmanEncoderTests.cpp
    HuffmanDecoderTests.cpp
    CompressionStatisticsTests.cpp
)
target_link_libraries(entrelis_core_tests PRIVATE entrelis_core GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(entrelis_core_tests)
