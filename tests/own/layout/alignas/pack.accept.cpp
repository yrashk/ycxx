// [dcl.align]/4, [temp.variadic]/5: an alignment-specifier with a pack expansion is a sequence of
// specifiers, one per element; the strictest applies (#303). This is libycxx's exec_basic
// `alignas(_Ts...)` and the deprecated aligned_union.
template <class... T> struct Types {
  alignas(T...) unsigned char buffer[4];
};
static_assert(alignof(Types<char, double, int>) == 8 && sizeof(Types<char, double, int>) == 8);
static_assert(alignof(Types<char>) == 1 && sizeof(Types<char>) == 4);
static_assert(alignof(Types<>) == 1);

template <unsigned long... N> struct Values {
  char lead;
  alignas(N...) char value;
};
static_assert(alignof(Values<2, 8, 4>) == 8 && __builtin_offsetof(Values<2, 8, 4>, value) == 8);
static_assert(alignof(Values<>) == 1 && sizeof(Values<>) == 2);

// A pattern with an operator, and a pack with a fixed specifier.
template <class... T> struct Doubled {
  alignas(sizeof(T) * 2 ...) alignas(2) char c;
};
static_assert(alignof(Doubled<char, short>) == 4 && alignof(Doubled<>) == 2);

// Ascending, where GCC's last request and the strictest agree.
template <class... T> struct alignas(T...) Head { char c; };
static_assert(alignof(Head<short, int>) == 4 && sizeof(Head<short, int>) == 4);
static_assert(alignof(Head<>) == 1);

template <class... T> struct Members {
  struct alignas(T...) Unit { char c; };
};
static_assert(alignof(Members<short, long>::Unit) == 8);
