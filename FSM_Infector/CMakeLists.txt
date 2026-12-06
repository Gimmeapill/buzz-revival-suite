cmake_minimum_required(VERSION 3.14)
project(FSM_Infector_Revival LANGUAGES C CXX)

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
    src/Tables.cpp
    src/dspchips/DSPChips.cpp
    src/Filters.cpp
)

# Include directories
include_directories(
    src
)

# The Plugin
add_library(fsm_infector_revival SHARED ${SOURCES})

# Link CLAP
target_link_libraries(fsm_infector_revival PRIVATE clap)

# Set output name
set_target_properties(fsm_infector_revival PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "Infector")

# Helper to print success
add_custom_command(TARGET fsm_infector_revival POST_BUILD
    COMMAND echo "Built plugin: $<TARGET_FILE:fsm_infector_revival>"
)

# Test Params
add_executable(test_params test_params.cpp ${SOURCES})
target_link_libraries(test_params PRIVATE clap)
