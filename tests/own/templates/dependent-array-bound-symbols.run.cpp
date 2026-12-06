// CHECKS: pick peer
#include "../coverage-checks.h"
// #1191 Itanium C++ ABI §5.1.5.6, §5.1.6, [temp.over.link]/5
// A function template's parameter whose array bound is a value-dependent expression mangles the
// bound as its <expression>: `A pl T_ Li1E _ i` for `[M + 1]`, `A st T_ _` for `[sizeof(T)]`,
// also through an alias template. The peer, compiled by the oracle, calls these
// specializations by name.
// PEER: dependent-array-bound-symbols-peer.cpp
template <int M> int pick(int (&)[M + 1]) { return 1; }
template <int M> int pick(int (&)[M * 2]) { return 2; }
template <class T> int own_size(T (&)[sizeof(T)]) { return 3; }
template <class T> int halves(const T (&)[sizeof(T) / 2]) { return 4; }
template <class T> using row = T[sizeof(T) + 1];
template <class T> int extent(row<T>&) { return 5; }
template <int M> using arr = int[M + 1];
template <int M> int plus(arr<M>&) { return 6; }

int peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int five[5]{}, six[6]{}, two[2]{};
  char one[1]{};
  const long ls[sizeof(long) / 2]{};
  row<char> r{};
  checks.fail_if("pick", (pick<4>(five) + pick<3>(six) + own_size(one) + halves(ls) + extent<char>(r) + plus<1>(two) != 21) ? true : false);
  const int final_status = peer() == 21 ? 0 : 2;
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
