cmake_minimum_required(VERSION 3.15)
project(PhatMan LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)
FetchContent_Declare(
  clap
  GIT_REPOSITORY https://github.com/free-audio/clap.git
  GIT_TAG        main
)
FetchContent_MakeAvailable(clap)

add_library(phat_man SHARED
    src/Plugin.cpp
)

target_include_directories(phat_man PRIVATE
    src
    ../common
    ${clap_SOURCE_DIR}/include
)

set_target_properties(phat_man PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "PhatMan")

if(UNIX AND NOT APPLE)
    set_target_properties(phat_man PROPERTIES LINK_FLAGS "-Wl,--no-undefined")
endif()
