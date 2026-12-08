// FLAGS: -std=c++26

#include <stdbool.h>
#include <stdbool.h>

#if defined(bool) || defined(true) || defined(false)
#error The Boolean keywords must remain keywords in C++
#endif

static_assert(__bool_true_false_are_defined == 1);
static_assert(bool(true) && !bool(false));
