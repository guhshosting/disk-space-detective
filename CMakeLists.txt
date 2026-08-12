cmake_minimum_required(VERSION 3.16)

project(disk-space-detective
  VERSION 1.0.0
  DESCRIPTION "A read-only Linux disk-usage investigator"
  LANGUAGES CXX
)

if(NOT UNIX OR APPLE)
  message(FATAL_ERROR "disk-space-detective targets Linux only (uses /proc, statvfs, and Linux-specific stat fields).")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE "RelWithDebInfo" CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

option(DSD_BUILD_TESTS "Build the disk-space-detective test suite" ON)
option(DSD_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
if(DSD_WARNINGS_AS_ERRORS)
  add_compile_options(-Werror)
endif()

include(GNUInstallDirs)

add_subdirectory(src)

if(DSD_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()

install(FILES man/disk-space-detective.1
  DESTINATION ${CMAKE_INSTALL_MANDIR}/man1
)
