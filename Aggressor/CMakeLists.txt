cmake_minimum_required(VERSION 3.14)
project(Oomek_Aggressor_Revival LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Fetch CLAP SDK
include(FetchContent)
FetchContent_Declare(
    clap
    GIT_REPOSITORY https://github.com/free-audio/clap.git
    GIT_TAG        main
)
FetchContent_MakeAvailable(clap)

# Source files
set(SOURCES
    src/Plugin.cpp
    src/Voice.cpp
)

# Include directories
include_directories(
    src
)

# The Plugin
add_library(oomek_aggressor_revival SHARED ${SOURCES})

# Link CLAP
target_link_libraries(oomek_aggressor_revival PRIVATE clap)

# Set output name
set_target_properties(oomek_aggressor_revival PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "Aggressor")

# Helper to print success
add_custom_command(TARGET oomek_aggressor_revival POST_BUILD
    COMMAND echo "Built plugin: $<TARGET_FILE:oomek_aggressor_revival>"
)

# Test Params
add_executable(test_aggressor_params test_params.cpp ${SOURCES})
target_link_libraries(test_aggressor_params PRIVATE clap)
