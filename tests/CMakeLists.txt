include(FetchContent)
FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG v1.17.0
    GIT_SHALLOW TRUE
)
set(gtest_force_shared_crt ON)
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)
add_subdirectory(unit)
add_subdirectory(format)

add_test(NAME entrelis.english
    COMMAND ${CMAKE_COMMAND}
        -DCLI=$<TARGET_FILE:entrelis_cli>
        -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/integration/EnglishRoundTrip.cmake
)
