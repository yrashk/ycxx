// CHECKS: static-operator from-namespace shape-101 shape-shape a-value a-twice a-operator f-value
// CHECKS: f-call f-same
#include "../coverage-checks.h"
// [expr.prim.id.qual], [over.oper.general], [expr.ref]: an operator-function-id qualified by a
// class names that class's member operator, as in `C::operator=(r)` from a derived class, through
// a member alias of a dependent base, and in a member access that suppresses virtual dispatch
// (#1787). Other class-qualified member accesses are #1136.
// libycxx's <fstream>, <sstream> and <syncstream> call `base::operator=(r)` (#2095).
// EXIT: 0
struct Static {
  static int operator[](int i) { return i; }
  static int operator()(int i) { return i; }
};

// At namespace scope and in default member initializers before other members.
int from_namespace = Static::operator()(2), from_subscript = Static::operator[](3);
struct Defaults {
  int m = Static::operator[](4);
  int n = Static::operator()(5);
  int sum() const { return m + n; }
  using Type = int;
  static constexpr Type k = 6;
};

struct Shape {
  virtual int operator()(int x) const { return x; }
  virtual bool operator==(const Shape&) const { return false; }
};
struct Circle : Shape {
  int operator()(int x) const override { return x + 100; }
  bool operator==(const Shape&) const override { return true; }
};

struct Base {
  int value = 0;
  Base& operator=(const Base& other) {
    value = other.value + 1;
    return *this;
  }
  int operator()(int x) const { return value + x; }
  bool operator==(const Base& other) const { return value == other.value; }
};

struct Derived : Base {
  using base = Base;
  Derived() = default;
  Derived(const Derived&) = default;
  Derived& operator=(const Derived& other) {
    Base::operator=(other);
    value += 10;
    return *this;
  }
  int twice(int x) const { return base::operator()(x) + Base::operator()(x); }
};

template <class T> struct Buffer {
  T value{};
  Buffer& operator=(const Buffer& other) {
    value = other.value + 1;
    return *this;
  }
  T operator()(T x) const { return value + x; }
  bool operator==(const Buffer& other) const { return value == other.value; }
};

template <class T> struct File : Buffer<T> {
  using base = Buffer<T>;
  File() = default;
  File(const File&) = default;
  File& operator=(const File& other) {
    if (this != &other) base::operator=(other);
    return *this;
  }
  T call(T x) const { return base::operator()(x) + Buffer<T>::operator()(0); }
  bool same(const File& other) const { return base::operator==(other); }
};

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  Defaults defaults;
  checks.fail_if("static-operator", (Static::operator[](4) + Static::operator()(1) != 5) ? true : false);
  checks.fail_if("from-namespace", (from_namespace + from_subscript + defaults.sum() + Defaults::k != 20) ? true : false);
  Circle circle;
  const Shape& shape = circle;
  checks.fail_if("shape-101", (shape(1) != 101 || shape.Shape::operator()(1) != 1) ? true : false);
  checks.fail_if("shape-shape", (!(shape == shape) || shape.Shape::operator==(shape)) ? true : false);

  Derived a, b;
  b.value = 4;
  a = b;
  checks.fail_if("a-value", (a.value != 15) ? true : false);
  checks.fail_if("a-twice", (a.twice(1) != 32) ? true : false);
  checks.fail_if("a-operator", (!a.operator==(a) || a.operator==(b)) ? true : false);

  File<int> f, g;
  g.value = 4;
  f = g;
  checks.fail_if("f-value", (f.value != 5) ? true : false);
  checks.fail_if("f-call", (f.call(1) != 11) ? true : false);
  checks.fail_if("f-same", (!f.same(f) || f.same(g)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
