# Bureau (https://bureau.tubatuba.net) as a null0 cart: its layout, text and
# painting, with QuickJS where it would use Hermes. Hermes and everything in
# bureau_js need threads, sockets and C++ exceptions, so none of that is built.
cmake_minimum_required(VERSION 3.24)
project(null0_bureau_cart C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_compile_options(-ffunction-sections -fdata-sections)
add_compile_options($<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
include_directories(BEFORE ${CMAKE_CURRENT_LIST_DIR}/shim)

include(${BUREAU_DIR}/third_party/dependencies.cmake)

file(GLOB BUREAU_CORE_SOURCES
  ${BUREAU_DIR}/src/tree/*.cpp
  ${BUREAU_DIR}/src/text/*.cpp
  ${BUREAU_DIR}/src/style/*.cpp
  ${BUREAU_DIR}/src/labels/*.cpp
  ${BUREAU_DIR}/src/view/*.cpp)
add_library(bureau_core STATIC ${BUREAU_CORE_SOURCES})
target_include_directories(bureau_core PUBLIC
  ${BUREAU_DIR}/include
  ${BUREAU_DIR}/src
  ${BUREAU_DIR}/src/tree
  ${BUREAU_DIR}/src/text
  ${BUREAU_DIR}/src/style
  ${BUREAU_DIR}/src/labels
  ${BUREAU_DIR}/src/view
  ${BUREAU_DIR}/third_party)
target_compile_definitions(bureau_core PUBLIC JSON_NOEXCEPTION)
target_link_libraries(bureau_core PUBLIC
  yogacore freetype harfbuzz bureau_unibreak_lib bureau_stb_headers bureau_nanosvg_headers)

add_library(quickjs STATIC
  ${QUICKJS_DIR}/quickjs.c
  ${QUICKJS_DIR}/libregexp.c
  ${QUICKJS_DIR}/libunicode.c
  ${QUICKJS_DIR}/dtoa.c)
target_include_directories(quickjs PUBLIC ${QUICKJS_DIR})
target_compile_definitions(quickjs PRIVATE _GNU_SOURCE QUICKJS_NG_BUILD)
target_compile_options(quickjs PRIVATE -funsigned-char -w)

# quickjs-cart.c is the JS carts' generated bindings, without their harness
add_executable(cart main.cpp ${NULL0_BINDINGS})
target_compile_definitions(cart PRIVATE NULL0_BINDINGS_ONLY)
target_include_directories(cart PRIVATE ${NULL0_INCLUDE})
target_link_libraries(cart PRIVATE bureau_core quickjs)
set_target_properties(cart PROPERTIES OUTPUT_NAME main SUFFIX .wasm)
target_link_options(cart PRIVATE
  -mexec-model=reactor
  -Wl,--gc-sections
  -Wl,--strip-all
  -Wl,--initial-memory=67108864
  -Wl,--max-memory=268435456
  -Wl,-z,stack-size=8388608)
