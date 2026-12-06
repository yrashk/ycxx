// CHECKS: v-value namespace-partial-w-1 const-namespace-w-0 run c-w-0 h-inner-w-0 hv-inner-w-1
// CHECKS: e-w-0 list-1-w-1 a-p-0-null a-s-0 plain-w-0-0
#include "../../coverage-checks.h"
// #1418 [class.mem.general], [dcl.init.aggr], [basic.start.static], [stmt.dcl]: folded array
// default member initializers in objects of static storage duration, static locals, const
// objects, members of members, arrays of such classes, and arrays of addresses.
// EXIT: 0
int global = 4;
const char text[] = "ab";

template <int N> struct Wd { unsigned long long w[N] = {}; };
template <int N> struct Partial { int w[N] = {1, 2}; };
template <int N> struct Holder { Partial<N> inner; int tail = 9; };  // a member of a member
template <int N> struct Addresses { int* p[N] = {&global}; const char* s[N] = {text, text + 1}; };
struct Plain { short w[2][2] = {{1}, {2, 3}}; };

Wd<3> namespace_object;
Partial<4> namespace_partial;
const Partial<3> const_namespace;

int run() {
  static Partial<3> local_static;
  if (local_static.w[0] != 1 || local_static.w[2] != 0) return 1;
  local_static.w[2] = 5;  // a static local is initialized once
  return 0;
}

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  for (unsigned long long v : namespace_object.w)
    checks.fail_if("v-value", (v != 0) ? true : false);
  checks.fail_if("namespace-partial-w-1", (namespace_partial.w[1] != 2 || namespace_partial.w[3] != 0) ? true : false);
  checks.fail_if("const-namespace-w-0", (const_namespace.w[0] != 1 || const_namespace.w[2] != 0) ? true : false);
  checks.fail_if("run", (run() || run() != 1) ? true : false);

  const Partial<2> c;
  checks.fail_if("c-w-0", (c.w[0] != 1 || c.w[1] != 2) ? true : false);
  Holder<3> h;
  checks.fail_if("h-inner-w-0", (h.inner.w[0] != 1 || h.inner.w[1] != 2 || h.inner.w[2] != 0 || h.tail != 9) ? true : false);
  Holder<3> hv{};
  checks.fail_if("hv-inner-w-1", (hv.inner.w[1] != 2 || hv.inner.w[2] != 0 || hv.tail != 9) ? true : false);
  Partial<2> many[3];
  for (const Partial<2>& e : many)
    checks.fail_if("e-w-0", (e.w[0] != 1 || e.w[1] != 2) ? true : false);
  Wd<2> list[2] = {};
  checks.fail_if("list-1-w-1", (list[1].w[1] != 0) ? true : false);

  Addresses<2> a;
  checks.fail_if("a-p-0-null", (a.p[0] != &global || a.p[1] != nullptr || *a.p[0] != 4) ? true : false);
  checks.fail_if("a-s-0", (a.s[0] != text || *a.s[1] != 'b') ? true : false);
  Plain plain;
  checks.fail_if("plain-w-0-0", (plain.w[0][0] != 1 || plain.w[0][1] != 0 || plain.w[1][0] != 2 || plain.w[1][1] != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
