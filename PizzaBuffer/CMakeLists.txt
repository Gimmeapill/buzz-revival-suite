cmake_minimum_required(VERSION 3.15)
project(PizzaBuffer VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

include(FetchContent)
FetchContent_Declare(
    clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG 1.2.2
)
FetchContent_MakeAvailable(clap)

add_library(PizzaBuffer MODULE
    src/Plugin.cpp
)

target_link_libraries(PizzaBuffer PRIVATE clap)
target_include_directories(PizzaBuffer PRIVATE src)

set_target_properties(PizzaBuffer PROPERTIES
    PREFIX ""
    SUFFIX ".clap"
    OUTPUT_NAME "PizzaBuffer"
)
