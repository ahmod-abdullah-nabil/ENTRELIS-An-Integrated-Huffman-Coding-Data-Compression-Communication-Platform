cmake_minimum_required(VERSION 3.25)

project(ENTRELIS VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()

add_subdirectory(src/core)
add_subdirectory(src/format)

add_executable(entrelis_cli app/cli.cpp)
target_link_libraries(entrelis_cli PRIVATE entrelis_format)
install(TARGETS entrelis_cli RUNTIME DESTINATION bin)
install(FILES
    examples/input/telegram.txt
    examples/input/station-letter.txt
    examples/input/alice-chapter-1.txt
    examples/input/alice.txt
    examples/output/station-letter.huf
    DESTINATION examples
)

option(BUILD_TESTING "Enable ENTRELIS tests" OFF)
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
