// The other side of template-move.run.cpp, compiled by Clang.
struct C { int v; C(int x) : v(x) {} C(const C&) = default; template <class T> C(T&& o) : v(o.v + 1000) {} };
struct W { C c; };
struct Nested { W w; long k; };
struct Derived : C { Derived(int x) : C(x) {} };
struct Pair { C c[2]; };
int p_w(W x, int z) { return x.c.v * 10 + z; }
int p_nested(Nested x) { return x.w.c.v * 100 + int(x.k); }
int p_derived(Derived x) { return x.v; }
int p_pair(Pair x) { return x.c[0].v * 10 + x.c[1].v; }
W r_w(int v) { return W{C(v)}; }
Nested r_nested(int v) { return Nested{W{C(v)}, 3}; }
Pair r_pair(int v) { return Pair{{C(v), C(v + 1)}}; }
int m_w(W x, int z); int m_nested(Nested x); int m_derived(Derived x); int m_pair(Pair x);
int peer_calls() {
  if (m_w(W{C(4)}, 2) != 42) return 21;
  W w{C(5)};
  if (m_w(w, 1) != 51) return 22;
  if (m_nested(Nested{W{C(6)}, 3}) != 603) return 23;
  if (m_derived(Derived(7)) != 7) return 24;
  if (m_pair(Pair{{C(1), C(2)}}) != 12) return 25;
  return 0;
}
