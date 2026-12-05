// #2117: `throw ()`, C++17's empty dynamic exception specification, is `noexcept(true)`
// ([diff.cpp17.except]). glibc's <math.h> writes it (`__iseqsig_type<float>::__call`), and
// GCC 16.2 and Clang 23.1.5 accept it in C++26 as an extension.
template <class> struct call;
template <> struct call<float> {
  static int run(float x, float y) throw () { return x == y; }
};
struct S {
  S() throw() {}
  ~S() throw () {}
  int get() const throw () { return 7; }
  virtual void v() throw () {}
};
void free_function() throw ();
void free_function() noexcept {}
template <class T> int generic(T x, T y) throw () { return call<T>::run(x, y); }
void (*plain)() throw () = free_function;

static_assert(noexcept(call<float>::run(1.0f, 1.0f)));
static_assert(noexcept(S{}.get()) && noexcept(free_function()) && noexcept(generic(1.0f, 2.0f)));
static_assert(__is_same(decltype(plain), void (*)() noexcept));

// A throw-expression with a parenthesized operand is still an expression.
static_assert(!noexcept(throw (3)));

int main() {
  S s;
  plain();
  return generic(2.0f, 2.0f) + s.get() - 8;
}
