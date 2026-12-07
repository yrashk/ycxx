// [except.ctor]/2: a cleanup that interrupts a return destroys its completed result.
// FLAGS: -fcompat=spec
constexpr int expected_local_trace = 2914;
constexpr int expected_operand_trace = 3921;
constexpr int expected_initialized_trace = 938214;
#include "returned-object-cleanup.hpp"
