// CHECKS: destroyed identity widened n-value
#include "../coverage-checks.h"
// #2383: in a function template, a captureless lambda whose result is deduced as void, or whose
// signature depends on a template parameter, converts to a pointer to function in each
// instantiation ([expr.prim.lambda.closure]/8, [temp.inst]). libycxx's make_exception_ptr assigns
// such a lambda to a `void (*)(void*)`.
#include <new>

int destroyed = 0;

struct Payload {
  int value;
  ~Payload() { destroyed += value; }
};

template <class E>
void (*destroyer())(void*) {
  void (*destroy)(void*) = nullptr;
  destroy = [](void* p) noexcept { static_cast<E*>(p)->~E(); };
  return destroy;
}

template <class T>
T (*identity())(T) {
  return [](T x) { return x; };
}

template <class T>
int (*widened())(int) {
  int (*f)(int) = [](int x) -> T { return x + 1; };
  return f;
}

template <class T>
void (*unary())(int*) {
  return +[](int* p) { *p += sizeof(T); };
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  void* storage = ::operator new(sizeof(Payload));
  destroyer<Payload>()(new (storage) Payload{5});
  ::operator delete(storage);
  checks.fail_if("destroyed", (destroyed != 5) ? true : false);
  checks.fail_if("identity", (identity<long>()(7) != 7) ? true : false);
  checks.fail_if("widened", (widened<int>()(8) != 9) ? true : false);
  int n = 0;
  unary<int>()(&n);
  checks.fail_if("n-value", (n != static_cast<int>(sizeof(int))) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
