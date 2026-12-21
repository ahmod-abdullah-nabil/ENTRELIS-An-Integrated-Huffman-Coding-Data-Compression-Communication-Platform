add_executable(entrelis_format_tests
    ArchiveNameTests.cpp
    Crc32Tests.cpp
    HufHeaderTests.cpp
    HufSerializerTests.cpp
    HufDeserializerTests.cpp
    FileCompressorTests.cpp
    FileDecompressorTests.cpp
)
set_target_properties(entrelis_format_tests PROPERTIES AUTOMOC OFF AUTOUIC OFF)
target_link_libraries(entrelis_format_tests PRIVATE entrelis_format GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(entrelis_format_tests)
