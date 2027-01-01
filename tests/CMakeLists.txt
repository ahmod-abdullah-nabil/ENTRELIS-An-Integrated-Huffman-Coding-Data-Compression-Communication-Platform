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

if(ENTRELIS_BUILD_GUI)
    find_package(Qt6 6.12.1 REQUIRED COMPONENTS Test)
    qt_add_executable(entrelis_shell_tests gui/StationTest.cpp)
    target_link_libraries(entrelis_shell_tests PRIVATE entrelis_ui Qt6::Test)
    if(WIN32 AND TARGET Qt6::QOffscreenIntegrationPlugin)
        get_target_property(entrelis_offscreen_type Qt6::QOffscreenIntegrationPlugin TYPE)
        if(entrelis_offscreen_type STREQUAL "MODULE_LIBRARY")
            add_custom_command(TARGET entrelis_shell_tests POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:entrelis_shell_tests>/platforms"
                COMMAND ${CMAKE_COMMAND} -E copy_if_different
                    "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>"
                    "$<TARGET_FILE_DIR:entrelis_shell_tests>/platforms"
                VERBATIM
            )
        endif()
    endif()
    add_test(NAME entrelis.shell COMMAND entrelis_shell_tests -o "-,txt")
    qt_add_executable(entrelis_link_tests networking/DuplexTest.cpp)
    target_link_libraries(entrelis_link_tests PRIVATE entrelis_transfer entrelis_station Qt6::Test)
    add_test(NAME entrelis.duplex COMMAND entrelis_link_tests)
endif()
