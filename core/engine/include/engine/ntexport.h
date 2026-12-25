#pragma once

// The NextToonz engine API (doc/nexttoonz_core_noqt.md, section 9, step 11).
//
// The rules of every header in include/engine/ (decision D3 of
// doc/nexttoonz_plan.md): no templates (not even the standard library's),
// no exceptions (every function is noexcept, errors come back as an
// nt::Status), no Qt types, no core types (TRasterPT, TFilePath, ...),
// strings in UTF-8 as const char *. A C ABI is derived from these headers
// mechanically when the first non-C++ caller (the iPad shell) needs one.
// The headers compile in the build without Qt; the implementation
// (nexttoonzengine) may link Qt until step 20.

#if defined(_WIN32)
#if defined(NT_ENGINE_BUILD)
#define NT_ENGINE_API __declspec(dllexport)
#else
#define NT_ENGINE_API __declspec(dllimport)
#endif
#else
#define NT_ENGINE_API __attribute__((visibility("default")))
#endif
