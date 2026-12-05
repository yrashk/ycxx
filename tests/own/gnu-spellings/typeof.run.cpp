// #2117: GNU `__typeof(e)` and `__typeof__(e)` are the type of e, its cv-qualifiers kept, without a
// reference; `__typeof(type-id)` is the type. glibc's <math.h> and bits/iscanonical.h write
// `(__typeof (x)) (x)` and `typedef __typeof (expr) T;`. GCC 16.2 and Clang 23.1.5 agree on each
// assertion.
int i;
int& r = i;
const int c = 1;
struct S { int m; };
S s;
static_assert(__is_same(__typeof(i), int));
static_assert(__is_same(__typeof((i)), int));
static_assert(__is_same(__typeof(r), int));
static_assert(__is_same(__typeof(c), const int));
static_assert(__is_same(__typeof(s.m), int));
static_assert(__is_same(__typeof(i + 1L), long));
static_assert(__is_same(__typeof(static_cast<int&&>(i)), int));
static_assert(__is_same(__typeof(int*), int*));
static_assert(__is_same(__typeof__(1.0f), float));
static_assert(__is_same(__typeof__(const S), const S));

#define iscanonical_of(x) ((void) (__typeof (x)) (x), 1)
inline int canonical(double v) { return iscanonical_of(v); }

template <class A, class B> int sum(A a, B b) {
  typedef __typeof (a + b) T;
  T t = a + b;
  return static_cast<int>(t * 2);
}

struct Holder {
  __typeof(i) value;
  __typeof__(c) constant = 4;
};

int main() {
  __typeof(s) copy = {5};
  Holder h{3};
  return canonical(1.0) + sum(1, 2.5) + copy.m + h.value + h.constant - 20;
}
