// wasi-libc's setjmp.h needs wasm exception-handling, which null0's native host
// can't run. FreeType's rasterizer is patched not to jump (freetype.patch);
// what's left only jumps on a corrupt font, so trap there
#pragma once

typedef int jmp_buf[1];

#define setjmp(buf) ((void)(buf), 0)
#define longjmp(buf, value) __builtin_trap()
