cmake_minimum_required(VERSION 3.16)
project(media-island LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus Network)

add_executable(media-island
    src/main.cpp
    src/mpris.cpp
    src/island.cpp
)

target_link_libraries(media-island PRIVATE Qt6::Widgets Qt6::DBus Qt6::Network)
