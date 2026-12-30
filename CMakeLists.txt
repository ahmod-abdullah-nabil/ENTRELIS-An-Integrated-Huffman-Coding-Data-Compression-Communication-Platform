cmake_minimum_required(VERSION 3.25)

project(ENTRELIS VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    add_compile_options(/utf-8)
endif()

# The Huffman core, archive format, and CLI build without Qt when ENTRELIS_BUILD_GUI is OFF.
add_subdirectory(src/core)
add_subdirectory(src/format)

add_executable(entrelis_benchmark app/benchmark.cpp)
target_link_libraries(entrelis_benchmark PRIVATE entrelis_core)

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

option(ENTRELIS_BUILD_GUI "Build the Qt desktop application" ON)
if(ENTRELIS_BUILD_GUI)
    find_package(Qt6 6.12.1 REQUIRED COMPONENTS Widgets Network Concurrent)
    qt_standard_project_setup()

    # The desktop UI uses station services for file and inspection workflows
    # and a separate transfer library for networking.
    add_library(entrelis_transfer STATIC
        src/networking/security/SessionCipher.cpp
        src/networking/security/SessionCipher.hpp
        src/networking/transfer/ArchiveLink.cpp
        src/networking/transfer/ArchiveLink.hpp
    )
    target_include_directories(entrelis_transfer PUBLIC src)
    target_link_libraries(entrelis_transfer PUBLIC Qt6::Network PRIVATE Qt6::Concurrent)
    if(WIN32)
        target_link_libraries(entrelis_transfer PRIVATE bcrypt)
    endif()

    qt_add_executable(entrelis WIN32 app/main.cpp)
    qt_add_library(entrelis_station STATIC
        src/application/services/HuffmanLab.cpp
        src/application/services/Inspection.cpp
        src/application/services/StationFiles.cpp
    )
    target_link_libraries(entrelis_station PUBLIC Qt6::Core entrelis_format)

    qt_add_library(entrelis_ui STATIC
        src/ui/MainWindow.cpp
        src/ui/MainWindow.hpp
        src/ui/StationTranslator.cpp
        src/ui/StationTranslator.hpp
        src/ui/pages/DecoderPage.cpp
        src/ui/pages/DecoderPage.hpp
        src/ui/pages/LabPage.cpp
        src/ui/pages/LabPage.hpp
        src/ui/pages/SettingsPage.cpp
        src/ui/pages/SettingsPage.hpp
        src/ui/pages/StudioPage.cpp
        src/ui/pages/StudioPage.hpp
        src/ui/themes/StudioStyle.cpp
        src/ui/themes/StudioStyle.hpp
        src/ui/widgets/CodeCellDelegate.cpp
        src/ui/widgets/CodeCellDelegate.hpp
        src/ui/widgets/CompressionViews.cpp
        src/ui/widgets/CompressionViews.hpp
        src/ui/widgets/OpenFileDialog.cpp
        src/ui/widgets/OpenFileDialog.hpp
        src/ui/widgets/PanelSplitter.cpp
        src/ui/widgets/PanelSplitter.hpp
        src/ui/widgets/StationHelp.cpp
        src/ui/widgets/StationHelp.hpp
        src/ui/widgets/StudioArtwork.cpp
        src/ui/widgets/StudioArtwork.hpp
    )
    qt_add_resources(entrelis_ui botanical
        PREFIX "/studio"
        BASE resources
        FILES
            resources/i18n/zh_CN.json
            resources/i18n/bn_BD.json
            resources/icons/check.svg
            resources/icons/chevron.svg
            resources/icons/chevron-dark.svg
            resources/images/foliage.png
            resources/styles/station.qss
            resources/styles/light.qss
    )
    target_include_directories(entrelis_ui PUBLIC src)
    target_compile_definitions(entrelis_ui PRIVATE ENTRELIS_VERSION="${PROJECT_VERSION}")
    target_link_libraries(entrelis_ui PUBLIC Qt6::Widgets PRIVATE Qt6::Concurrent entrelis_station entrelis_transfer)
    target_link_libraries(entrelis PRIVATE entrelis_ui)

    install(TARGETS entrelis RUNTIME DESTINATION bin)
    if(WIN32)
        install(FILES docs/QuickStart.txt DESTINATION .)
        target_sources(entrelis PRIVATE resources/entrelis.rc)
        target_include_directories(entrelis PRIVATE resources)
        # Deploy shared Qt libraries and plugins beside the build-tree executable for manual launch.
        get_target_property(entrelis_qt_type Qt6::Core TYPE)
        if(entrelis_qt_type STREQUAL "SHARED_LIBRARY")
            add_custom_command(TARGET entrelis POST_BUILD
                COMMAND Qt6::windeployqt --no-translations --no-compiler-runtime
                        "$<TARGET_FILE:entrelis>"
                COMMENT "Deploying Qt beside entrelis.exe for manual launch"
                VERBATIM
            )
        endif()
        install(FILES resources/icons/ENTRELIS.ico DESTINATION .)
        # Deploy Qt separately into the installation layout when installing the app.
        qt_generate_deploy_app_script(
            TARGET entrelis
            OUTPUT_SCRIPT deploy_station
            NO_TRANSLATIONS
        )
        install(SCRIPT ${deploy_station})
    endif()
endif()

option(BUILD_TESTING "Enable ENTRELIS tests" OFF)
include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
