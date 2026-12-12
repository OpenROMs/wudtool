add_library(cdecrypt_core STATIC
  cdecrypt.c
  aes.c
  sha1.c
  util.c
)
target_include_directories(cdecrypt_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(cdecrypt_core PRIVATE
  _GNU_SOURCE
  AES_ROM_TABLES
)
set_target_properties(cdecrypt_core PROPERTIES
  C_STANDARD 99
  C_STANDARD_REQUIRED ON
  POSITION_INDEPENDENT_CODE ON
)
if(MSVC)
  target_compile_options(cdecrypt_core PRIVATE /W3)
else()
  target_compile_options(cdecrypt_core PRIVATE -Wall -Wextra -Wno-multichar -Wno-unknown-pragmas)
endif()
