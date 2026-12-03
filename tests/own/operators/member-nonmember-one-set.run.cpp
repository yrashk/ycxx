// [over.match.oper]/3, [over.match.best.general]: the member candidates of the left operand's class
// and the non-member candidates of a binary operator are ranked as one set (#1851). A viable
// member does not win over a better non-member, and members that are ambiguous among themselves
// do not make the call ambiguous when a non-member beats them all.
// EXIT: 0

// A better non-member over a viable member.
struct A { int operator<<(long) { return 1; } };
int operator<<(A&, int) { return 2; }

// Members ambiguous among themselves; an exact non-member.
struct B { int operator<<(bool) { return 1; } int operator<<(const void*) { return 1; } };
int operator<<(B&, const char*) { return 2; }

// A better member over a viable non-member.
struct C { int operator+(int) { return 1; } };
int operator+(C&, long) { return 2; }

// A non-member function template with an exact match over a converting member.
struct D { int operator<<(long) { return 1; } };
template <class T> int operator<<(D&, T) { return 2; }

// Equal conversions: the non-template non-member over a member template.
struct E { template <class T> int operator-(T) { return 1; } };
int operator-(E&, int) { return 2; }

// A const object: the non-const member is not viable.
struct F { bool operator==(int) { return false; } };
bool operator==(const F&, int) { return true; }

// A member of a base class needs a derived-to-base conversion of the object.
struct G0 { int operator*(int) { return 1; } };
struct G : G0 {};
int operator*(G&, int) { return 2; }

// Found by argument-dependent lookup.
namespace n {
struct H { int operator%(double) { return 1; } };
int operator%(H&, int) { return 2; }
}  // namespace n

// A stream-like class template: arithmetic and pointer members, character and string
// non-member templates.
namespace s {
template <class Ch> struct Out {
  int operator<<(bool) { return 1; }
  int operator<<(int) { return 2; }
  int operator<<(const void*) { return 3; }
  int operator<<(const volatile void*) { return 4; }
};
template <class Ch> int operator<<(Out<Ch>&, Ch) { return 5; }
template <class Ch> int operator<<(Out<Ch>&, const Ch*) { return 6; }
}  // namespace s

// Compound assignment.
struct K { K& operator+=(long) { v = 1; return *this; } int v = 0; };
K& operator+=(K& k, int) { k.v = 2; return k; }

// Partial ordering of a member template with a non-member one: the member has a new first
// parameter for its object ([temp.func.order]/3).
struct P {};
template <class T> struct Q { template <class R> int operator*(R&) { return 1; } };
template <class T, class R> int operator*(T&, R&) { return 2; }
template <class T> struct U { template <class R> int operator/(R) { return 1; } };
template <class R> int operator/(U<P>&, R*) { return 2; }

// In a function template, resolved when it is instantiated.
template <class T> int shift(T& t) { return t << 1; }

int main() {
  A a;
  if (shift(a) != 2) return 18;
  if ((a << 1) != 2) return 1;
  if ((a << 1L) != 1) return 2;
  B b;
  if ((b << "x") != 2) return 3;
  C c;
  if (c + 1 != 1) return 4;
  D d;
  if ((d << 1) != 2) return 5;
  E e;
  if (e - 1 != 2) return 6;
  if (e - 1.0 != 1) return 7;
  const F f{};
  if (!(f == 1)) return 8;
  G g;
  if (g * 1 != 2) return 9;
  n::H h;
  if (h % 1 != 2) return 10;
  s::Out<char> out;
  if ((out << "hello ") != 6) return 11;
  if ((out << 42) != 2) return 12;
  if ((out << 'x') != 5) return 13;
  // `out << &i` needs the qualification tie-breaker between the pointer members (#1852).
  if ((out << true) != 1) return 15;
  P pa;
  Q<P> q;
  if (q * pa != 1) return 19;
  U<P> u;
  if (u / &pa != 2) return 20;
  if (u / 1 != 1) return 21;
  K k;
  k += 1;
  if (k.v != 2) return 16;
  k += 1L;
  if (k.v != 1) return 17;
  return 0;
}
