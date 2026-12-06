// CHECKS: union-array-lifetime probed-then-called called
#include "../coverage-checks.h"
// #2443: a specialization that only a constraint's satisfaction check instantiates is checked
// but gets no code. The check is a constant evaluation that nothing runs ([temp.constr.atomic]/3),
// so its callees' definitions are not required either. libycxx's `<inplace_vector>` probes P3074
// this way. ycxx used to emit `run<elem>` without the definitions it calls, and on x86-64 Linux
// without the unwind cleanup for `h`. A use outside the constraint emits a specialization as usual.
// EXIT: 0
template <bool B> struct bc { static constexpr bool value = B; };
struct elem {
  int v;
  constexpr elem(int x) : v(x) {}
  constexpr ~elem() {}
};
template <class T> union holder {
  T d[2];
  constexpr holder() {}
  constexpr ~holder() {}
};
template <class T> constexpr void make(T* p, int x) { p->v = x; }
template <class T> constexpr bool run() {
  holder<T> h;
  make(h.d + 0, 1);
  return true;
}
template <class T> concept probed = requires { typename bc<run<T>()>; };
// Evaluating `run<elem>()` reads an inactive union member, so the requirement is not satisfied.
inline constexpr bool union_array_lifetime = probed<elem>;  // as `<inplace_vector>` writes it

// Instantiated by a constraint first, then called: emitted with what it calls.
template <class T> union box {
  T d[2];
  constexpr box() {}
  constexpr ~box() {}
};
template <class T> constexpr void set(T* p, int x) { p->v = x; }
template <class T> constexpr bool called() {
  box<T> b;
  T e(1);
  set(&e, 2);
  return e.v == 2;
}
template <class T> concept probed_then_called = requires { typename bc<called<T>()>; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("union-array-lifetime", (union_array_lifetime || probed<elem>) ? true : false);
  checks.fail_if("probed-then-called", (probed_then_called<elem> && !called<elem>()) ? true : false);
  const int final_status = called<elem>() ? 0 : 3;
  checks.check("called", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
