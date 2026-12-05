cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(DiscordSilence VERSION 1.4.0)

add_library(${PROJECT_NAME} SHARED src/main.cpp src/audio.cpp src/popup.cpp)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "Chua dat bien moi truong GEODE_SDK")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
setup_geode_mod(${PROJECT_NAME})

target_link_libraries(${PROJECT_NAME} ole32 winmm)
