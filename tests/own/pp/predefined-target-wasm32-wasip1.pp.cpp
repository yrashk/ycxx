// #2549: the wasm32-wasip1 predefined macros against Clang for the same target.
// FLAGS: --target=wasm32-wasip1
// ORACLE: clang
// XFAIL: gcc GCC does not support --target and has different predefined macros
#include "predefined-target.h"
