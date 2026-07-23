cmake_minimum_required(VERSION 3.14)
project(bipe_demo_api VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(demo_api
    Main.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../src/ParserDimacs.cpp"
)

target_include_directories(demo_api PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../src"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdParty/glucose-3.0"
)

include(FetchContent)
set(OPTREE_GIT_URL "https://github.com/jm62300/optree.git")
FetchContent_Declare(
    optree
    GIT_REPOSITORY ${OPTREE_GIT_URL}
    GIT_TAG        v1.0.0
)
FetchContent_MakeAvailable(optree)

find_package(ZLIB REQUIRED)

find_library(BIPE_LIB
    NAMES bipe libbipe
    PATHS "${CMAKE_CURRENT_SOURCE_DIR}/../../build"
    NO_DEFAULT_PATH
    REQUIRED
)

target_link_libraries(demo_api PRIVATE
    ${BIPE_LIB}
    optree
    ZLIB::ZLIB
)
