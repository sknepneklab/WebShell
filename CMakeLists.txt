# The engine alone. It needs only a C++20 compiler and no library.
# The same file builds it natively and, through emcmake, for WebAssembly.

cmake_minimum_required(VERSION 3.16)
project(WebShell CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
if(EMSCRIPTEN)
  add_compile_options(-fwasm-exceptions -msimd128)
  add_link_options(-fwasm-exceptions -sALLOW_MEMORY_GROWTH=1 -sSTACK_SIZE=1MB)
endif()

# The part that comes from ActiveShells; see engine/activeshell/VERSION and webshell.patch
file(GLOB ACTIVE CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/engine/activeshell/src/*.cpp)
add_library(activeshell STATIC ${ACTIVE})
target_include_directories(activeshell SYSTEM PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine/shims ${CMAKE_CURRENT_SOURCE_DIR}/engine/activeshell/src)
target_compile_options(activeshell PRIVATE -w $<$<CONFIG:Release>:-O3>)

add_library(webshell STATIC engine/src/shapes.cpp engine/src/shell.cpp)
target_include_directories(webshell PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine/src)
target_compile_options(webshell PRIVATE -Wall -Wextra $<$<CONFIG:Release>:-O3>)
target_link_libraries(webshell PUBLIC activeshell)

enable_testing()
add_executable(engine_tests engine/tests/test_engine.cpp)
target_link_libraries(engine_tests webshell)
add_test(NAME engine COMMAND engine_tests)

if(EMSCRIPTEN)
  target_link_options(engine_tests PRIVATE -sEXIT_RUNTIME=1)
  # The module for the web page: webshell.mjs and webshell.wasm
  add_executable(webshell_module engine/bindings/bindings.cpp)
  set_target_properties(webshell_module PROPERTIES OUTPUT_NAME webshell SUFFIX .mjs)
  target_link_libraries(webshell_module webshell embind)
  target_link_options(webshell_module PRIVATE
    -sMODULARIZE=1 -sEXPORT_ES6=1 -sEXPORT_NAME=createWebShell -sENVIRONMENT=web,worker,node -sFILESYSTEM=0)
endif()
