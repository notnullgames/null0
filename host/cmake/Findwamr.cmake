# the system we build *for* - the host system is wrong when cross-compiling (android)
string(TOLOWER ${CMAKE_SYSTEM_NAME} WAMR_BUILD_PLATFORM)
if(CMAKE_OSX_ARCHITECTURES STREQUAL "x86_64")
  # WAMR looks at the mac it's built on, and would pick arm assembly for this
  set (WAMR_BUILD_TARGET X86_64)
elseif(CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
  set (WAMR_BUILD_TARGET AARCH64)
endif()
# don't set WAMR_BUILD_INVOKE_NATIVE_GENERAL: it passes every arg as 32-bit int,
# so a 64-bit host gets garbage for f32, f64 and i64
set (WAMR_BUILD_INTERP 1)
set (WAMR_BUILD_DEBUG_INTERP 0)
set (WAMR_BUILD_FAST_INTERP 1)
set (WAMR_BUILD_AOT 0)
set (WAMR_BUILD_LIBC_BUILTIN 0)
set (WAMR_BUILD_LIBC_WASI 0)
if(NOT DEFINED WAMR_BUILD_SIMD)
  set (WAMR_BUILD_SIMD 1)
endif()
set (WAMR_BUILD_REF_TYPES 1)
set (WAMR_BUILD_GC 1)
set (WAMR_BUILD_TAIL_CALL 1)
set (WAMR_BUILD_DUMP_CALL_STACK 1)
set (WAMR_BUILD_CUSTOM_NAME_SECTION 1)
if(ANDROID)
  # WAMR's guard-page trick walks the native thread's stack, and on android
  # (NativeActivity's thread) that runs into the real guard page and SIGSEGVs
  # in wasm_runtime_full_init. software bounds-checks work everywhere
  set (WAMR_DISABLE_HW_BOUND_CHECK 1)
  set (WAMR_DISABLE_STACK_HW_BOUND_CHECK 1)
endif()

FetchContent_Declare(wamr
  URL https://github.com/bytecodealliance/wasm-micro-runtime/archive/refs/heads/master.zip
)
FetchContent_MakeAvailable(wamr)
include (${wamr_SOURCE_DIR}/build-scripts/runtime_lib.cmake)
