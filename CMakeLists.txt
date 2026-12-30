cmake_minimum_required(VERSION 3.25)
project(kepce VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

add_compile_options(-Wall -Wextra)
set(KEPCE_SANITIZE "" CACHE STRING "address,undefined veya thread")
if(KEPCE_SANITIZE)
  add_compile_options(-fsanitize=${KEPCE_SANITIZE} -fno-omit-frame-pointer)
  add_link_options(-fsanitize=${KEPCE_SANITIZE})
endif()

add_subdirectory(core)
add_subdirectory(cli)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(tests)
endif()
