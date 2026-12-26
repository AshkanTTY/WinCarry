#pragma once
#include <mutex>
namespace wincarry {
// CPU diagnostics share a bump-allocated JIT pool and must never overlap.
inline std::mutex runtimeMutex;
}
