// CHECKS: by-reference by-copy simple-capture init-capture call forward nested member explicit-object mixed returned passed
#include "../coverage-checks.h"
// #1127 [expr.prim.lambda.capture], [temp.variadic]: a generic lambda's body expands the
// enclosing function's parameter pack, which its capture captures element by element. Each
// specialization of its call operator expands the pack again over those captures. Empty and
// nonempty packs.
// EXIT: 0
int sum() { return 0; }
template <class T, class... R> int sum(T t, R... r) { return int(t) + sum(r...); }

template <class... A> int by_reference(A... a) { return [&](auto k) { return k + (0 + ... + a); }(1); }
template <class... A> int by_copy(A... a) { return [=](auto k) { return k + (a + ... + 0); }(1); }
template <class... A> int simple_capture(A... a) { return [a...](auto k) { return k * sum(a...); }(2); }
template <class... A> int init_capture(A... a) { return [... xs = a](auto k) { return k + sum(xs...); }(3); }
template <class... A> int call(A... a) { return [&](auto k) { return sum(a..., k); }(4); }
template <class... A> int forward(A&&... a) {
  return [&](auto k) { return k + sum(static_cast<A&&>(a)...); }(5);
}
// A by-reference capture of the outer closure's copy is #2504.
template <class... A> int nested(A... a) {
  const int copies = [=](auto k) { return [=](auto j) { return j + k + (a + ... + 0); }(1); }(1);
  return copies + [&](auto k) { return [&](auto j) { return j * k * (a + ... + 0); }(1); }(1);
}
struct Base {
  int base = 10;
  template <class... A> int member(A... a) { return [&, this](auto k) { return base + k + (0 + ... + a); }(0); }
  template <class Self, class... A> int operator()(this Self&& self, A&&... a) {
    return [&](auto) { return self.base + (0 + ... + static_cast<A&&>(a)); }(0);
  }
};
// An expansion of both the enclosing pack and the lambda's own.
template <class... A> int mixed(A... a) { return [&](auto... xs) { return (0 + ... + (a * xs)); }(a...); }
template <class... A> auto returned(A... a) { return [=](auto k) { return k + (0 + ... + a); }; }
// Called by another function template's specialization: the enclosing template parameters too.
template <class F, class... A> int apply(F f, A... a) { return f(a...); }
template <class... T> int passed(T... ts) {
  return apply([&](auto... xs) { return (0 + ... + xs) * (0 + ... + ts) * int(sizeof...(T)); }, ts...);
}
template <class T> int passed_type(T t) { return apply([&](auto x) { return x * int(sizeof(T)) + t; }, 3); }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  int failures = 0;
  failures += checks.fail_if("by-reference", by_reference() != 1 || by_reference(1, 2, 3) != 7);
  failures += checks.fail_if("by-copy", by_copy() != 1 || by_copy(1, 2) != 4);
  failures += checks.fail_if("simple-capture", simple_capture() != 0 || simple_capture(1, 2) != 6);
  failures += checks.fail_if("init-capture", init_capture() != 3 || init_capture(1, 2) != 6);
  failures += checks.fail_if("call", call() != 4 || call(1, 2) != 7);
  int x = 3;
  failures += checks.fail_if("forward", forward() != 5 || forward(x, 4) != 12);
  failures += checks.fail_if("nested", nested() != 2 || nested(1, 2) != 8);
  Base b;
  failures += checks.fail_if("member", b.member() != 10 || b.member(1, 2) != 13);
  failures += checks.fail_if("explicit-object", b() != 10 || b(1, 2) != 13);
  failures += checks.fail_if("mixed", mixed() != 0 || mixed(1, 2) != 5);
  failures += checks.fail_if("returned", returned()(1) != 1 || returned(1, 2)(3) != 6);
  failures += checks.fail_if("passed", passed() != 0 || passed(1, 2) != 18 || passed_type(1) != 13);
  return failures;
}

int main() {
  Coverage checks;
  const int failures = exercise(checks);
  checks.report();
  return failures == 0 && checks.passed() ? 0 : 1;
}
