// FLAGS: -fcompat=clang
constexpr int expected_local_trace = 214;
constexpr int expected_operand_trace = 321;
constexpr int expected_initialized_trace = 93214;
#include "returned-object-cleanup.hpp"
