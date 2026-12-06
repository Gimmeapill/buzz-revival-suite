cmake_minimum_required(VERSION 3.15)
project(WoodOne LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
  clap
  GIT_REPOSITORY https://github.com/free-audio/clap.git
  GIT_TAG        main
)
FetchContent_MakeAvailable(clap)

add_library(wood_one SHARED
    src/Plugin.cpp
    src/Voice.cpp
)

target_include_directories(wood_one PRIVATE
    src
    ../common
    ${clap_SOURCE_DIR}/include
)

set_target_properties(wood_one PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "WoodOne")

if(UNIX AND NOT APPLE)
    set_target_properties(wood_one PROPERTIES LINK_FLAGS "-Wl,--no-undefined")
endif()
