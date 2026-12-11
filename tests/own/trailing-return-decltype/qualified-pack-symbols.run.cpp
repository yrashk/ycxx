// CHECKS: qualified nested specialization global explicit peer
#include "../coverage-checks.h"
// #1115 [dcl.type.decltype], Itanium C++ ABI §5.1.6
// A trailing `decltype` calls a member template that a non-dependent class qualifies. The callee
// stays unresolved: Clang 23, as spec mode, writes each qualifier level, `sr 1S E 4call`; GCC 16
// writes the class type, `sr 1S 4call`, so a GCC-built test cannot link with this Clang peer.
// `global` adds an argument: Clang writes an expression equivalent to an earlier one as that one.
// XFAIL: gcc GCC writes `sr <class type> <name>` for a class-qualified callee; the peer is Clang's
// PEER: qualified-pack-symbols-peer.cpp
// EXIT: 0
namespace n {
struct S { template <class... A> static int call(A...) { return 2; } };
template <class X> struct T { template <class... A> static int call(A...) { return 3; } };
}  // namespace n
struct S { template <class... A> static int call(A... a) { return int(sizeof...(a)); } };

template <class... A> auto qualified(A... a) -> decltype(S::call(a...)) { return S::call(a...); }
template <class... A> auto nested(A... a) -> decltype(n::S::call(a...)) { return n::S::call(a...); }
template <class... A> auto specialization(A... a) -> decltype(n::T<int>::call(a...)) { return n::T<int>::call(a...); }
template <class... A> auto global(A... a) -> decltype(::S::call(0, a...)) { return ::S::call(0, a...); }
template <class... A> auto explicit_(A... a) -> decltype(S::call<A...>(a...)) { return S::call<A...>(a...); }

int peer();

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("qualified", (qualified() != 0 || qualified(1, 2.0) != 2) ? true : false);
  checks.fail_if("nested", (nested(1) != 2) ? true : false);
  checks.fail_if("specialization", (specialization(1) != 3) ? true : false);
  checks.fail_if("global", (global(1) != 2) ? true : false);
  checks.fail_if("explicit", (explicit_(1, 2) != 2) ? true : false);
  const int final_status = peer() == 11 ? 0 : 3;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
