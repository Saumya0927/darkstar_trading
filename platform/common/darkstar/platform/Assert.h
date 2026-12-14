#pragma once

namespace darkstar::platform {

[[noreturn]] void assertion_failed(const char* expression, const char* file, int line) noexcept;

}  // namespace darkstar::platform

#ifdef DARKSTAR_ASSERTIONS
#define DARKSTAR_ASSERT(condition)                                                                 \
    ((condition) ? static_cast<void>(0)                                                            \
                 : ::darkstar::platform::assertion_failed(#condition, __FILE__, __LINE__))
#else
// sizeof keeps the condition unevaluated but still "used", so release builds warn about nothing.
#define DARKSTAR_ASSERT(condition) static_cast<void>(sizeof((condition) ? 1 : 0))
#endif
