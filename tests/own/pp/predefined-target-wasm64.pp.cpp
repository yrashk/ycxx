// #2549: the wasm64-unknown-unknown predefined macros against Clang for the same target.
// FLAGS: --target=wasm64-unknown-unknown
// ORACLE: clang
// XFAIL: gcc GCC does not support --target and has different predefined macros
#include "predefined-target.h"
