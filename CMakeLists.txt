cmake_minimum_required(VERSION 3.16)
project(MarginX LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-Wall -Wextra)
find_package(Threads REQUIRED)

# 計算の中核。ファイル、プロセス、画面に触れない
add_library(marginx_core STATIC
  src/core/circuit.cpp
  src/core/judgement.cpp
  src/core/margin.cpp
  src/core/optimize.cpp)
target_include_directories(marginx_core PUBLIC include)

add_library(marginx_support STATIC
  src/support/parallel.cpp
  src/support/process.cpp)
target_link_libraries(marginx_support PUBLIC marginx_core Threads::Threads)

add_library(marginx_app STATIC src/app/analysis.cpp)
target_link_libraries(marginx_app PUBLIC marginx_core marginx_support)

add_library(marginx_adapters STATIC
  src/adapters/config.cpp
  src/adapters/netlist.cpp
  src/adapters/report.cpp
  src/adapters/simulators.cpp)
target_link_libraries(marginx_adapters PUBLIC marginx_core marginx_support)

add_library(marginx_cli STATIC src/cli/help.cpp src/cli/menu.cpp src/cli/options.cpp)
target_link_libraries(marginx_cli PUBLIC marginx_core marginx_adapters)

add_executable(MarginX src/cli/main.cpp)
target_link_libraries(MarginX PRIVATE marginx_cli marginx_app marginx_adapters)
install(TARGETS MarginX RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
