// Compiled by Clang: the peer of long-double-records.run.cpp.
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

S1 main_s1(S1 a, int k);
Dur<long double> main_dur(int i, Dur<long double> a, double d, Dur<long double> b);
U2 main_u2(U2 a);
long double main_many(S1 a, S1 b, S1 c, S1 d, S1 e, S1 f, S1 g, S1 h, S1 i, long double j, int k);

S1 peer_s1(S1 a, long double b) { return {a.x * 2 + b}; }
A1 peer_a1(A1 a) { return {{a.x[0] + 1}}; }
EB peer_eb(int i, EB a) {
  EB r;
  r.x = a.x + i;
  return r;
}
Dur<long double> peer_dur(Dur<long double> a, Dur<long double> b) { return Dur<long double>(a.count() - b.count()); }
M1 peer_m1(M1 a) { return {a.x + a.i, a.i + 1}; }
M2 peer_m2(M2 a) { return {a.d + 1, a.x * 4}; }
U1 peer_u1(U1 a) {
  U1 r;
  r.x = a.x + 1;
  return r;
}
U2 peer_u2(U2 a) {
  U2 r;
  r.x = a.x + 2;
  return r;
}
U3 peer_u3(U3 a) {
  U3 r;
  r.x = a.x + 3;
  return r;
}
U6 peer_u6(U6 a) { return {a.x + 6}; }
long double peer_many(S1 a, S1 b, S1 c, S1 d, S1 e, S1 f, S1 g, S1 h, S1 i, long double j, int k) {
  return a.x + 2 * b.x + 3 * c.x + 4 * d.x + 5 * e.x + 6 * f.x + 7 * g.x + 8 * h.x + 9 * i.x + 10 * j + 11 * k;
}

// Clang calls back into ycxx's functions.
int peer_calls_back() {
  if (main_s1({1.25L}, 3).x != 4.25L) return 1;
  const Dur<long double> d = main_dur(1, Dur<long double>(2.5L), 0.5, Dur<long double>(4));
  if (d.count() != 1 + 2.5L * 2 + 0.5 * 4 + 4 * 8) return 2;
  U2 u;
  u.x = 0.75L;
  if (main_u2(u).x != 1.75L) return 3;
  if (main_many({1}, {1}, {1}, {1}, {1}, {1}, {1}, {1}, {1}, 1, 1) != 66) return 4;
  return 0;
}
