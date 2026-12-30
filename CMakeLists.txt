cmake_minimum_required(VERSION 3.16)
project(EstagiBrowser VERSION 1.0.0 LANGUAGES CXX)

option(ESTAGIBROWSER_BUILD_CORE "Build portable core library" ON)
option(ESTAGIBROWSER_BUILD_ENGINE_MOCK "Build Linux host IPC engine mock" ON)
option(ESTAGIBROWSER_BUILD_ENGINE_STUB "Build BB10 libscreen content_shell_stub" OFF)
option(ESTAGIBROWSER_BUILD_UI "Build BlackBerry Cascades UI" OFF)
option(ESTAGIBROWSER_BUILD_TESTS "Build automated CTest suite" ON)

if(NOT QNX AND NOT CMAKE_SYSTEM_NAME STREQUAL "QNX" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
    set(CMAKE_CXX_STANDARD 11)
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
else()
    add_compile_options(-fno-use-cxa-atexit)
endif()

# Gera SchemaSql.hpp a partir de docs/05-modelo-dados-sqlite.sql como literal C padrao
# compativel com C++98/11/17/20 e Dinkumware STL do QNX 6.5.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/docs/05-modelo-dados-sqlite.sql" SQL_LINES ENCODING UTF-8)
set(ESTAGIBROWSER_C_ESCAPED_SQL "")
foreach(LINE IN LISTS SQL_LINES)
    string(REPLACE "\\" "\\\\" ESC "${LINE}")
    string(REPLACE "\"" "\\\"" ESC "${ESC}")
    string(APPEND ESTAGIBROWSER_C_ESCAPED_SQL "    \"${ESC}\\n\"\n")
endforeach()

set(ESTAGIBROWSER_GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${ESTAGIBROWSER_GENERATED_DIR}/estagibrowser/core")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/core/cmake/SchemaSql.hpp.in"
    "${ESTAGIBROWSER_GENERATED_DIR}/estagibrowser/core/SchemaSql.hpp"
    @ONLY
)

if(ESTAGIBROWSER_BUILD_CORE)
    add_subdirectory(core)
endif()

if(ESTAGIBROWSER_BUILD_ENGINE_MOCK)
    add_subdirectory(engine/mock)
endif()

if(ESTAGIBROWSER_BUILD_ENGINE_STUB)
    add_subdirectory(engine/stub_bb10)
endif()

if(ESTAGIBROWSER_BUILD_UI)
    add_subdirectory(ui)
endif()

if(ESTAGIBROWSER_BUILD_TESTS AND NOT QNX AND NOT CMAKE_SYSTEM_NAME STREQUAL "QNX" AND NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
    enable_testing()
    add_subdirectory(tests)
endif()
