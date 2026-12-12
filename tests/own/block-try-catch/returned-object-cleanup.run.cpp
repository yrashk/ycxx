// [except.ctor]/2: a cleanup that interrupts a return destroys its completed result.
// XFAIL: ycxx@darwin-arm64 ycxx's own Mach-O link does not take handler LSDAs yet (#72).
// CHECKS: result-after-handler return-operands initialized-local failed-constructor
#if defined(TEST_CLANG_COMPATIBILITY) || (defined(__clang__) && !defined(__ycxx__))
constexpr int expected_local_trace = 214;
constexpr int expected_operand_trace = 321;
constexpr int expected_initialized_trace = 93214;
#elif defined(TEST_GCC_COMPATIBILITY) || !defined(__ycxx__)
constexpr int expected_local_trace = 2194;
constexpr int expected_operand_trace = 3219;
constexpr int expected_initialized_trace = 938214;
#else
constexpr int expected_local_trace = 2914;
constexpr int expected_operand_trace = 3921;
constexpr int expected_initialized_trace = 938214;
#endif
#include "returned-object-cleanup.hpp"
