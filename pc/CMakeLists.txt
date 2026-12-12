# nfs_the_run - ReXGlue Recompiled Project
#
# The SDK package provides rexglue_project and the rexglue_setup_* functions.

cmake_minimum_required(VERSION 3.25)
project(nfs_the_run LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (REXSDK_DIR)
  add_subdirectory("${REXSDK_DIR}" rexglue-sdk)
else ()
  find_package(rexglue 0.13.1 REQUIRED CONFIG)
endif ()
if (NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/dll_targets.cmake")
  message(FATAL_ERROR "Run python tools/generate.py at the repository root before configuring the PC build.")
endif ()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
rexglue_project(nfs_the_run OUTPUT_DIR generated/default)

# An incremental SDK codegen run may rewrite just one of the guest modules.
add_custom_command(TARGET nfs_the_run_codegen POST_BUILD
  COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/../tools/generate.py" --apply-only
  VERBATIM)

# Host sources. src/main.cpp stays on the executable.
set(NFSTHERUN_HOST_SOURCES src/nfs_the_run_hooks.cpp)

# OBJECT and never STATIC, an archive drops the REX_EXPORT symbols.
add_library(nfs_the_run_common OBJECT ${NFSTHERUN_HOST_SOURCES})
rexglue_setup_host_library(nfs_the_run_common)

if (WIN32)
  add_executable(nfs_the_run WIN32 src/main.cpp)
else ()
  add_executable(nfs_the_run src/main.cpp)
endif ()

rexglue_setup_target(nfs_the_run)
target_link_libraries(nfs_the_run PRIVATE nfs_the_run_common)
