// [dcl.align]/5: the strictest of a class template's alignment-specifiers (#303).
// XFAIL: gcc GCC 16.2 takes the last nonzero request, here alignof(T) == 1. [dcl.align] requires 16.
template <class T, unsigned N> struct alignas(N) alignas(T) Pair { char c; };
static_assert(alignof(Pair<char, 16>) == 16 && sizeof(Pair<char, 16>) == 16);
static_assert(alignof(Pair<int, 2>) == 4);
