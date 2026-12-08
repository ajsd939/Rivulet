cmake_minimum_required(VERSION 3.25)

project(Rivulet VERSION 0.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets)
find_package(LibtorrentRasterbar CONFIG REQUIRED)

add_library(TorrentClientCore
    include/torrent_client/main_window.h
    include/torrent_client/transfer_engine.h
    src/main_window.cpp
    src/transfer_engine.cpp
)
target_include_directories(TorrentClientCore PUBLIC include)
target_link_libraries(TorrentClientCore
    PUBLIC
        Qt6::Widgets
        LibtorrentRasterbar::torrent-rasterbar
)

add_executable(TorrentClient WIN32
    src/main.cpp
    resources/rivulet.qrc
    resources/rivulet.rc
)
set_target_properties(TorrentClient PROPERTIES OUTPUT_NAME "Rivulet")
target_include_directories(TorrentClient PRIVATE resources)
target_link_libraries(TorrentClient
    PRIVATE
        TorrentClientCore
)
if(WIN32)
    target_link_libraries(TorrentClient PRIVATE Advapi32)
endif()

set(_vcpkg_runtime_dir "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
if(WIN32)
    set(_qt_windows_platform_plugin
        "${_vcpkg_runtime_dir}/Qt6/plugins/platforms/qwindows.dll")
    if(NOT EXISTS "${_qt_windows_platform_plugin}")
        message(FATAL_ERROR "Qt Windows platform plugin not found: ${_qt_windows_platform_plugin}")
    endif()
    add_custom_target(TorrentClientQtPlatformPlugin ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:TorrentClient>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${_qt_windows_platform_plugin}"
            "$<TARGET_FILE_DIR:TorrentClient>/platforms"
        VERBATIM
    )
    add_dependencies(TorrentClient TorrentClientQtPlatformPlugin)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(TorrentClientTests
        resources/rivulet.qrc
        tests/torrent_input_test.cpp
    )
    target_link_libraries(TorrentClientTests PRIVATE
        Qt6::Test
        TorrentClientCore
    )
    add_test(NAME TorrentClientTests COMMAND TorrentClientTests)
    set_tests_properties(TorrentClientTests PROPERTIES
        ENVIRONMENT
            "QT_QPA_PLATFORM=minimal;QT_PLUGIN_PATH=${_vcpkg_runtime_dir}/Qt6/plugins"
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${_vcpkg_runtime_dir}/bin"
    )
endif()
