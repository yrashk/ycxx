// N3096 6.2.7 and 6.7.6.3. The callback result changes even though its parameters agree.
#include "api.h"
typedef int (*Narrow)(struct Pair, int, long long);
int install(Read);
int install(Narrow); //! error:5
