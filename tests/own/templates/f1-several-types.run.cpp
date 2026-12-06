// CHECKS: a-value c-value t l-value pa r1-w find-first-xs find-first-xs-2 find-first-cs area-12
// CHECKS: area-25 area-16
#include "../coverage-checks.h"
// ζ f1 (#88): one template used with many argument types, fundamental, pointer and class types
// (classes passed by reference), each use a separate specialization; member functions of the
// argument's class called from the template body ([temp.inst], [temp.deduct.call],
// [temp.res]).
// EXIT: 0
template<class T>
void swap_vals(T& a, T& b) {
  T t = a;
  a = b;
  b = t;
}

template<class T>
T* find_first(T* begin, T* end, const T& v) {
  for (T* p = begin; p != end; ++p)
    if (*p == v) return p;
  return end;
}

struct Rect {
  int w;
  int h;
  int width() const { return w; }
  int height() const { return h; }
};

struct Square {
  int side;
  int width() const { return side; }
  int height() const { return side; }
};

template<class T>
int area(const T& s) { return s.width() * s.height(); }

template<class T>
void grow(T& s) { s.w = s.w + 1; }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  int a = 1, b = 2;
  swap_vals(a, b);
  checks.fail_if("a-value", (a != 2 || b != 1) ? true : false);
  char c = 'x', d = 'y';
  swap_vals(c, d);
  checks.fail_if("c-value", (c != 'y' || d != 'x') ? true : false);
  bool t = true, f = false;
  swap_vals(t, f);
  checks.fail_if("t", (t || !f) ? true : false);
  long l = 10, m = 20;
  swap_vals(l, m);
  checks.fail_if("l-value", (l != 20 || m != 10) ? true : false);
  int* pa = &a;
  int* pb = &b;
  swap_vals(pa, pb);
  checks.fail_if("pa", (pa != &b || pb != &a) ? true : false);
  Rect r1{1, 2}, r2{3, 4};
  swap_vals(r1, r2);
  checks.fail_if("r1-w", (r1.w != 3 || r2.h != 2) ? true : false);
  int xs[4] = {5, 6, 7, 8};
  checks.fail_if("find-first-xs", (find_first(xs, xs + 4, 7) != xs + 2) ? true : false);
  checks.fail_if("find-first-xs-2", (find_first(xs, xs + 4, 9) != xs + 4) ? true : false);
  char cs[3] = {'a', 'b', 'c'};
  checks.fail_if("find-first-cs", (find_first(cs, cs + 3, 'b') != cs + 1) ? true : false);
  checks.fail_if("area-12", (area(r1) != 12) ? true : false);
  Square sq{5};
  checks.fail_if("area-25", (area(sq) != 25) ? true : false);
  grow(r1);
  checks.fail_if("area-16", (area(r1) != 16) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
