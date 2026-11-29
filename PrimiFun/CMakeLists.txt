cmake_minimum_required(VERSION 3.15)
project(PrimiFun LANGUAGES C CXX)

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
    src/dsp
    ${clap_SOURCE_DIR}/include
)

# Define the shared library (plugin)
add_library(primi_fun SHARED ${SOURCES})

# Link libraries
target_link_libraries(primi_fun PRIVATE)

# Set output name to PrimiFun
set_target_properties(primi_fun PROPERTIES PREFIX "" SUFFIX ".clap" OUTPUT_NAME "PrimiFun")

if(UNIX AND NOT APPLE)
    set_target_properties(primi_fun PROPERTIES LINK_FLAGS "-Wl,--no-undefined")
endif()

# Test executable (optional, for verification)
add_executable(test_primes src/test_primes.cpp) # Will create this later
target_link_libraries(test_primes PRIVATE primi_fun)
target_sources(test_primes PRIVATE src/Plugin.cpp src/Voice.cpp) # Re-include sources or make obj lib
# Better: Make an OBJECT library for logic to share between plugin and test
add_library(primi_lib OBJECT ${SOURCES})
target_link_libraries(primi_lib PUBLIC) 
target_include_directories(primi_lib PUBLIC src src/dsp ${clap_SOURCE_DIR}/include)

# Redefine targets using object lib to avoid double compilation if desired, 
# or just keep simple for now. Let's keep it simple mostly.
# Actually, for test_primes to access internal classes, we usually just compile sources again.
