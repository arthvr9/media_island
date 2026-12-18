cmake_minimum_required(VERSION 3.16)
project(media-island LANGUAGES CXX)

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "$ENV{HOME}/.local" CACHE PATH "" FORCE)
endif()
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)
find_package(PkgConfig REQUIRED)
pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb xcb-shape)

add_executable(media-island
    src/main.cpp
    src/mpris.cpp
    src/island.cpp
    src/blob.cpp
    src/x11.cpp
)

target_link_libraries(media-island PRIVATE Qt6::Widgets Qt6::DBus Qt6::Network PkgConfig::XCB)

configure_file(media-island.desktop.in media-island.desktop @ONLY)

install(TARGETS media-island)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/media-island.desktop
        DESTINATION "$ENV{HOME}/.config/autostart")
