// Peer side of unnamed-member.run.cpp, compiled by Clang.

struct Outer {
  enum { tag = 1 };
  struct {
    short lo, hi;
  } pair;
  struct {
    int x;
  } second;
};

int peer_read_pair(const decltype(Outer::pair)* p) { return p->lo + p->hi; }
int peer_sum_second(decltype(Outer::second) s) { return s.x * 2; }
decltype(Outer::pair) peer_make_pair(short a, short b) { return {a, b}; }
