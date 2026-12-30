// [dcl.link] and [dcl.fct]. The same C function cannot take two different callbacks.
#include "api.h"
typedef int (*Narrow)(Pair, int, long long);
extern "C" int install(Read);
extern "C" int install(Narrow); //! error
