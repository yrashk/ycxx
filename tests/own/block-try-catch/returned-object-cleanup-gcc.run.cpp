// FLAGS: -fcompat=gcc
constexpr int expected_local_trace = 2194;
constexpr int expected_operand_trace = 3219;
constexpr int expected_initialized_trace = 938214;
#include "returned-object-cleanup.hpp"
