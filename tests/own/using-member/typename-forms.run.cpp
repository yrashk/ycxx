// CHECKS: t y-value data assert z-value
#include "../coverage-checks.h"
// `using typename` declarators at namespace scope and as members, in lists with other
// using-declarators, each followed by another kind of member-declaration, which the item
// splitter must still find ([namespace.udecl], [temp.res.general]/4). (#1425)
namespace N {
struct S { int v = 1; };
using T = int;
}  // namespace N
using typename N::S;
using typename N::T;
struct B {
  using X = int;
  using Y = long;
  int u = 2;
  enum { e = 3 };
  static constexpr int s = 4;
};
template <class Base> struct List : Base {  // then a member function
  using Base::u, typename Base::X, typename Base::Y;
  X f() const { return u; }
};
template <class Base> struct Data : Base {  // then a data member
  using typename Base::X;
  X d = 5;
};
template <class Base> struct Nested : Base {  // then a nested class
  using typename Base::Y;
  struct In { Y y = 6; };
};
template <class Base> struct Access : Base {  // then an access-specifier and a static member
  using typename Base::X;
private:
  static constexpr X hidden = 7;
public:
  static X get() { return hidden; }
};
template <class Base> struct Assert : Base {  // then a static_assert
  using typename Base::X;
  static_assert(sizeof(X) == sizeof(int));
  using Base::e;
};
template <class Base> struct Template : Base {  // then a member template and a friend
  using typename Base::Y;
  template <class U> static Y twice(U k) { return k * 2; }
  friend int befriended(Template) { return 8; }
};
template <class Base> struct Enum : Base {  // then an enumeration and a type alias
  using typename Base::X;
  enum Local { local = 9 };
  using Z = X;
};
template <class Base> struct Last : Base {  // then the class's end
  using typename Base::X;
};
struct Plain : B {  // the same in an ordinary class, then a member function
  using typename B::X, B::s;
  X g() const { return s; }
};
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int bad = 0;
  S s;
  T t = s.v;
  if (checks.fail_if("t", bool(t != 1))) bad |= 1;
  List<B>::Y y = List<B>{}.f();
  if (checks.fail_if("y-value", bool(y != 2))) bad |= 2;
  if (checks.fail_if("data", bool(Data<B>{}.d != 5 || Nested<B>::In{}.y != 6 || Access<B>::get() != 7))) bad |= 4;
  if (checks.fail_if("assert", bool(Assert<B>::e != 3 || Template<B>::twice(5) != 10 || befriended(Template<B>{}) != 8))) bad |= 8;
  Enum<B>::Z z = Enum<B>::local;
  Last<B>::X x = 10;
  if (checks.fail_if("z-value", bool(z != 9 || x != 10 || Plain{}.g() != 4))) bad |= 16;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
