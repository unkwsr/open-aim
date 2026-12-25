#pragma once

#include <d3dcommon.h>

#include <cstddef>

namespace av::render {

// Milliseconds this thread spent in cached_compile, for the AIMVAL_LOAD_TIMES log of a viewmodel load.
inline thread_local double shader_compile_ms = 0;

// D3DCompile with the same arguments, compiled once per process and kept on disk between runs.
// The key is the source, name, defines, entry, target, both flag words and the loaded compiler, so a change to
// any of them compiles again. Thread-safe. A call with an include handler is not cached.
// Disk: %AIMVAL_SHADER_CACHE%, else %APPDATA%/AimVal/shader-cache; without either, the cache stays in memory.
HRESULT cached_compile(const void* source, std::size_t size, const char* name, const D3D_SHADER_MACRO* defines,
                       ID3DInclude* include, const char* entry, const char* target, unsigned flags1,
                       unsigned flags2, ID3DBlob** code, ID3DBlob** errors);

}
