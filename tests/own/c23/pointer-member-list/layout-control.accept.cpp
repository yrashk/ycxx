// [dcl.ptr] and [class.mem]. The two pointers share a pointee type and differ in their own cv.
#include "window.h"
static_assert(__is_same(decltype(Window::first), const Octet *const));
static_assert(__is_same(decltype(Window::last), const Octet *volatile));
static_assert(sizeof(Window) == 32 && alignof(Window) == 8);
static_assert(__builtin_offsetof(Window, first) == 8 && __builtin_offsetof(Window, last) == 16);
static_assert(__builtin_offsetof(Window, end) == 24);
