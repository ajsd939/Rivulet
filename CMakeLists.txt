cmake_minimum_required(VERSION 3.25)

project(TorrentClient VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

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

add_executable(TorrentClient WIN32 src/main.cpp)
target_link_libraries(TorrentClient
    PRIVATE
        TorrentClientCore
)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
    add_executable(TorrentClientTests
        tests/torrent_input_test.cpp
    )
    target_link_libraries(TorrentClientTests PRIVATE
        Qt6::Test
        TorrentClientCore
    )
    add_test(NAME TorrentClientTests COMMAND TorrentClientTests)
    set(_vcpkg_runtime_dir "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}")
    set_tests_properties(TorrentClientTests PROPERTIES
        ENVIRONMENT
            "QT_QPA_PLATFORM=minimal;QT_PLUGIN_PATH=${_vcpkg_runtime_dir}/Qt6/plugins"
        ENVIRONMENT_MODIFICATION
            "PATH=path_list_prepend:${_vcpkg_runtime_dir}/bin"
    )
endif()
