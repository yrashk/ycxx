// CHECKS: c-u c t k-value-null v-sum f-twice sizeof-z static-cast-d
#include "../coverage-checks.h"
// Member using-declarations naming a base's member types, data members, static data members and
// enumerators ([namespace.udecl]/1, /3, /16, [class.member.lookup], [temp.res.general]/4,
// [dcl.typedef]): the names are members of the derived class, with the using-declaration's
// access, in ordinary and in class templates whose base is dependent or reached through a member
// alias, as libycxx's containers name their bases' types. (#1425)
struct B {
  using size_type = unsigned;
  int u = 3;
  enum { e = 4 };
};
template <class T> struct C : T {
  using typename T::size_type;
  using T::u;
  using T::e;
};
struct D : B {
  using B::u;
  using B::e;
};

// A protected base member made public by the using-declaration.
struct Hidden {
protected:
  int value = 1;
  using type = long;
  enum Kind { kind = 2 };
  static const int shared = 4;
};
struct Shown : Hidden {
public:
  using Hidden::value;
  using Hidden::type;
  using Hidden::kind;
  using Hidden::shared;
};

// A dependent base named through a member alias, as `using base = ...; using typename
// base::size_type;`, and the names used in the class's own declarations and bodies.
template <class T> struct Store {
  using size_type = unsigned long;
  using pointer = T*;
  size_type count = 2;
  static constexpr int limit = 8;
  enum { tag = 5 };
};
template <class T> class Vec : private Store<T> {
  using base = Store<T>;

public:
  using typename base::size_type;
  using typename base::pointer;
  using base::limit;
  using base::tag;

private:
  using base::count;

public:
  size_type size() const { return count; }
  static size_type twice(size_type k) { return k * 2; }
  pointer null() const { return nullptr; }
  int sum() const { return int(count) + limit + tag; }
  int bound[tag];
};

// A derived class of the derived class finds the names as its base's members.
struct Further : D {
  size_type twice() const { return u * 2; }
};

// An enumerator names an array bound in the class, and a data member is named in a member
// function's body.
struct Sized : B {
  using B::e;
  using B::u;
  int a[e];
  int copy() const { return u + 1; }
};

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int bad = 0;
  C<B> c;
  D d;
  C<B>::size_type n = 1;
  if (checks.fail_if("c-u", bool(c.u + d.u + D::e + n != 11))) bad |= 1;
  if (checks.fail_if("c", bool(C<B>::e != 4 || c.e != 4))) bad |= 2;
  Shown s;
  Shown::type t = s.value + Shown::kind + s.shared + Shown::shared;
  if (checks.fail_if("t", bool(t != 11))) bad |= 4;
  Vec<int> v;
  Vec<int>::size_type k = v.size();
  if (checks.fail_if("k-value-null", bool(k != 2 || Vec<int>::twice(3) != 6 || v.null() != nullptr))) bad |= 8;
  if (checks.fail_if("v-sum", bool(v.sum() != 15 || Vec<int>::limit != 8 || sizeof(v.bound) != 5 * sizeof(int)))) bad |= 16;
  Further f;
  if (checks.fail_if("f-twice", bool(f.twice() != 6 || f.u != 3 || Further::e != 4))) bad |= 32;
  Sized z;
  if (checks.fail_if("sizeof-z", bool(sizeof(z.a) != 4 * sizeof(int) || z.copy() != 4))) bad |= 64;
  d.u = 9;
  if (checks.fail_if("static-cast-d", bool(static_cast<B&>(d).u != 9))) bad |= 128;
  return bad;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
