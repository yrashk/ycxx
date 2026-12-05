// #285. Data members of a class template specialization, and data members that are all in one
// base class ([dcl.struct.bind]/6): through an empty derived class, under an empty base, two
// levels down, in a class template base, by copy and by reference.
// EXIT: 0
template <class A, class B> struct P { A a; B b; };
struct Empty {};
struct B { int x; long y; };
struct D : B {};
struct DD : D {};
struct E : Empty { int a; int b; };
template <class T> struct TB { T first; T second; };
struct TD : TB<short> {};
template <class T> struct TT : TB<T> {};
struct WithStatic : B { static int counter; };
int WithStatic::counter = 9;

template <class T> int sum(const P<T, T>& p) {
  auto [u, v] = p;
  return int(u + v);
}

int main() {
  P<int, long> p{1, 2};
  auto [x0, y0] = p;
  auto& [rx, ry] = p;
  rx = 5;
  if (x0 + int(y0) != 3 || p.a != 5 || sum(P<char, char>{3, 4}) != 7) return 1;

  DD dd{};
  dd.x = 1;
  dd.y = 2;
  auto& [x, y] = dd;
  x = 10;
  if (dd.x != 10 || y != 2) return 2;
  E e{{}, 3, 4};
  auto [a, b] = e;
  if (a + b != 7) return 3;
  TD td{};
  td.first = 5;
  td.second = 6;
  const auto& [f, s] = td;
  if (f + s != 11) return 4;
  TT<char> tt{};
  tt.first = 7;
  auto [c, d] = tt;
  if (c + d != 7) return 5;
  WithStatic w{};
  w.x = 1;
  auto [wx, wy] = w;
  return wx + int(wy) + WithStatic::counter == 10 ? 0 : 6;
}
