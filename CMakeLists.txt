cmake_minimum_required(VERSION 3.20)

project(wudtool VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

add_subdirectory(vendor/cdecrypt)

add_executable(wudtool
  src/main.cpp
  src/common.cpp
  src/wux_format.cpp
  src/wud_reader.cpp
  src/disc.cpp
  src/cmd_compress.cpp
  src/cmd_decompress.cpp
  src/cmd_extract.cpp
  src/cmd_decrypt.cpp
  src/cmd_verify.cpp
)

target_include_directories(wudtool PRIVATE
  ${CMAKE_CURRENT_SOURCE_DIR}/include
  ${CMAKE_CURRENT_SOURCE_DIR}/vendor/cli11
)

target_compile_definitions(wudtool PRIVATE WUDTOOL_VERSION="${PROJECT_VERSION}")
target_link_libraries(wudtool PRIVATE cdecrypt_core)

if(MSVC)
  target_compile_options(wudtool PRIVATE /W4)
else()
  target_compile_options(wudtool PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS wudtool RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
  add_test(NAME wudtool_help COMMAND wudtool --help)
  add_test(NAME wudtool_compress_help COMMAND wudtool compress --help)
  add_test(NAME wudtool_decompress_help COMMAND wudtool decompress --help)
  add_test(NAME wudtool_extract_help COMMAND wudtool extract --help)
  add_test(NAME wudtool_decrypt_help COMMAND wudtool decrypt --help)
  add_test(NAME wudtool_verify_help COMMAND wudtool verify --help)

  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME wudtool_roundtrip
      COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/roundtrip.py
              $<TARGET_FILE:wudtool>)
  endif()
endif()
