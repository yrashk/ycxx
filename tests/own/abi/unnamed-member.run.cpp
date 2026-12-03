// #1646: Itanium C++ ABI §5.1.5.5 unnamed nested class mangling (`Ut_`, `Ut0_`, `Ut1_`,
// shared counter with unnamed enum/union) and by-value/pointer layout interop with Clang.
// PEER: unnamed-member-peer.cpp
// EXIT: 0

struct Outer {
  enum { tag = 1 };
  struct {
    short lo, hi;
  } pair;
  struct {
    int x;
  } second;
};

int peer_read_pair(const decltype(Outer::pair)* p);
int peer_sum_second(decltype(Outer::second) s);
decltype(Outer::pair) peer_make_pair(short a, short b);

int main() {
  Outer o{{19, 23}, {7}};
  if (peer_read_pair(&o.pair) != 42) return 1;
  if (peer_sum_second(o.second) != 14) return 2;
  auto made = peer_make_pair(5, 8);
  if (made.lo != 5 || made.hi != 8) return 3;
  return 0;
}
