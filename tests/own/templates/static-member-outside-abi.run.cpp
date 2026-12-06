// CHECKS: n-address x peer-sum
#include "../coverage-checks.h"
// #256: a class template specialization's static data member defined outside the class has vague
// linkage: each unit that uses it defines it, weak, under its Itanium ABI name (§5.1.2, §5.2.4).
// The peer, compiled by the oracle, defines and writes the same objects; the linker keeps one.
// PEER: static-member-outside-abi-peer.cpp
// EXIT: 0
template <class T> struct X { static int n; };
template <class T> int X<T>::n = 5;
struct id { int n = 7; };
template <class C, class O> struct NP { static id i; };
template <class C, class O> id NP<C, O>::i;
template <class C> struct S { template <class T> static int m; };
template <class C> template <class T> int S<C>::m = sizeof(T) + sizeof(C);
void peer_bump();  // increments X<int>::n, NP<char, int>::i.n and S<int>::m<char>
int peer_sum();
int* n_address() { return &X<int>::n; }
id* i_address() { return &NP<char, int>::i; }
int* m_address() { return &S<int>::m<char>; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("n-address", (*n_address() != 5 || i_address()->n != 7 || *m_address() != 5) ? true : false);
  peer_bump();
  checks.fail_if("x", (X<int>::n != 6 || NP<char, int>::i.n != 8 || S<int>::m<char> != 6) ? true : false);
  const int final_status = peer_sum() == 20 ? 0 : 3;
  checks.check("peer-sum", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
