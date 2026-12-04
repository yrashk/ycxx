// #1910: classes holding a long double, by value across objects of ycxx and Clang, both ways.
// On x86-64 Linux (AMD64 psABI §3.2.3) a long double is X87 then X87UP: a record of one alone
// (`S1`, `A1`, `EB`, `Dur`, `U6`) passes in memory and returns in ST0; one merged with another
// class is MEMORY (`U1`, `U3`), except where INTEGER covers both eightbytes (`U2`, two GPRs);
// a larger one is MEMORY (`M1`, `M2`). On AArch64 Linux a long double is binary128, and a record
// of them is a homogeneous aggregate; on Apple arm64 it is a double.
// PEER: long-double-records-peer.cpp
// EXIT: 0
struct S1 { long double x; };
struct A1 { long double x[1]; };
struct Empty {};
struct EB : Empty { long double x; };
template <class R> class Dur {
  R r_;
 public:
  constexpr Dur() = default;
  constexpr explicit Dur(R r) : r_(r) {}
  constexpr R count() const { return r_; }
};
struct M1 { long double x; int i; };
struct M2 { double d; long double x; };
union U1 { long double x; int i; };
union U2 { long double x; long long w[2]; };
union U3 { long double x; double d[2]; };
union U6 { long double x; };

S1 peer_s1(S1 a, long double b);
A1 peer_a1(A1 a);
EB peer_eb(int i, EB a);
Dur<long double> peer_dur(Dur<long double> a, Dur<long double> b);
M1 peer_m1(M1 a);
M2 peer_m2(M2 a);
U1 peer_u1(U1 a);
U2 peer_u2(U2 a);
U3 peer_u3(U3 a);
U6 peer_u6(U6 a);
long double peer_many(S1 a, S1 b, S1 c, S1 d, S1 e, S1 f, S1 g, S1 h, S1 i, long double j, int k);
int peer_calls_back();

S1 main_s1(S1 a, int k) { return {a.x + k}; }
Dur<long double> main_dur(int i, Dur<long double> a, double d, Dur<long double> b) {
  return Dur<long double>(i + a.count() * 2 + d * 4 + b.count() * 8);
}
U2 main_u2(U2 a) {
  U2 r;
  r.x = a.x + 1;
  return r;
}
long double main_many(S1 a, S1 b, S1 c, S1 d, S1 e, S1 f, S1 g, S1 h, S1 i, long double j, int k) {
  return a.x + 2 * b.x + 3 * c.x + 4 * d.x + 5 * e.x + 6 * f.x + 7 * g.x + 8 * h.x + 9 * i.x + 10 * j + 11 * k;
}

int main() {
  if (peer_s1({1.5L}, 0.25L).x != 3.25L) return 1;
  if (peer_a1({{2.5L}}).x[0] != 3.5L) return 2;
  EB eb;
  eb.x = 0.5L;
  if (peer_eb(2, eb).x != 2.5L) return 3;
  if (peer_dur(Dur<long double>(5), Dur<long double>(0.75L)).count() != 4.25L) return 4;
  const M1 m1 = peer_m1({1.5L, 2});
  if (m1.x != 3.5L || m1.i != 3) return 5;
  const M2 m2 = peer_m2({0.5, 1.25L});
  if (m2.d != 1.5 || m2.x != 5) return 6;
  U1 u1;
  u1.x = 0.5L;
  if (peer_u1(u1).x != 1.5L) return 7;
  U2 u2;
  u2.x = 0.5L;
  if (peer_u2(u2).x != 2.5L) return 8;
  U3 u3;
  u3.x = 0.5L;
  if (peer_u3(u3).x != 3.5L) return 9;
  if (peer_u6({0.5L}).x != 6.5L) return 10;
  if (peer_many({1}, {2}, {3}, {4}, {5}, {6}, {7}, {8}, {9}, 10, 11) != 1 + 4 + 9 + 16 + 25 + 36 + 49 + 64 + 81 + 100 + 121)
    return 11;
  // A discarded record result still leaves ST0 on x86-64.
  for (int i = 0; i < 20; ++i) peer_s1({1}, 1);
  if (const int r = peer_calls_back()) return 20 + r;
  return 0;
}
