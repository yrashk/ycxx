// [dcl.typedef] and [class.mem]. The second declarator retains the pointer qualification.
#include "objects.h"
static_assert(__is_same(decltype(Directory::right), const char *const));
static_assert(__is_same(decltype(Directory::stop), int (*volatile)(int)));
static_assert(__builtin_offsetof(Directory, right) == 16);
static_assert(__builtin_offsetof(Directory, stop) == 32);
static_assert(sizeof(Directory) == 48 && alignof(Directory) == 8);
