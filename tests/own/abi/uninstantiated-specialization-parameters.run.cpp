// [dcl.fct.def.general]/2, [temp.inst]/2: a function definition's class parameter and return
// types are complete in its body, so a by-value specialization that nothing else uses is
// instantiated there and passes by the System V calling convention (#2165).
#include <initializer_list>

template <class T> struct Pair { T a, b; };
template <class T> struct Big { T v[5]; };

struct Member { void f(std::initializer_list<double>) {} };
struct Constructor {
  int n;
  Constructor(std::initializer_list<int> l) : n(0) {}
};
void free_function(std::initializer_list<long>) {}
inline void inline_function(std::initializer_list<char>) {}
static void internal_function(std::initializer_list<short>) {}
void pair_parameter(Pair<int>) {}
void big_parameter(Big<long>) {}
Pair<char> pair_result() { return {}; }
std::initializer_list<float> list_result() { return {}; }

// Called after the definition instantiated the specialization.
int sum(std::initializer_list<unsigned> l) {
  int s = 0;
  for (unsigned x : l) s += int(x);
  return s;
}
int pair_sum(Pair<unsigned char> p) { return p.a + p.b; }
long big_sum(Big<unsigned long> b) { return long(b.v[0] + b.v[4]); }

int main() {
  if (sum({1, 2, 3}) != 6) return 1;
  if (pair_sum({4, 5}) != 9) return 2;
  if (big_sum({{1, 0, 0, 0, 6}}) != 7) return 3;
  return 0;
}
