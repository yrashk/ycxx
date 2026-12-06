// STDOUT-CHECKS: static-subscript-lifetime*3 static-call-lifetime*4
// #296: a static `operator[]` or `operator()` ([over.sub], [over.call]) still evaluates its object
// expression ([expr.ref]/2), and a prvalue object is materialized and destroyed at the end of the
// full-expression ([class.temporary]/4).
// STDOUT: make
// STDOUT: index 3
// STDOUT: destroy
// STDOUT: make
// STDOUT: call 4
// STDOUT: destroy
// STDOUT: done
#include <cstdio>

struct S {
  ~S() { std::puts("destroy"); }
  static int operator[](int i) { std::printf("index %d\n", i); return i; }
  static int operator()(int i) { std::printf("call %d\n", i); return i; }
};
S make() { std::puts("make"); return {}; }

struct Static {
  static constexpr int operator[](int a, int b) { return a * b; }
  static constexpr int operator[]() { return 5; }
};
static_assert(Static{}[6, 7] == 42 && Static{}[] == 5);

int main() {
  int index = make()[3];
  int call = make()(4);
  Static s;
  const Static* p = &s;
  if (index != 3 || call != 4 || s[2, 3] != 6 || (*p)[] != 5) return 1;
  std::puts("done");
  return 0;
}
