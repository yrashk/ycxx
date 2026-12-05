// #2598 [dcl.ambig.res], [dcl.decl.general]: `T(static_cast<U>(e))` and the like cannot be a
// parameter declaration, since no declarator begins with these keywords or with `!`, so
// `md v(month(static_cast<unsigned>(m)))` declares an object, not a function.
// EXIT: 0
struct month {
  explicit month(unsigned v) : v(v) {}
  unsigned v;
};
struct day {
  explicit day(unsigned v) : v(v) {}
  unsigned v;
};
struct md {
  md(month m, day d) : s(m.v + d.v) {}
  explicit md(month m) : s(m.v) {}
  unsigned s;
};

struct Base {
  virtual ~Base() = default;
  unsigned n = 9;
};
struct Derived : Base {};
struct Ptr {
  explicit Ptr(const Base* p) : p(p) {}
  const Base* p;
};
struct Count {
  explicit Count(int* p) : n(*p) { delete p; }
  int n;
};
struct Flag {
  explicit Flag(bool b) : b(b) {}
  bool b;
};
struct Self {
  int k = 4;
  int own() const {
    const Ptr p(Ptr(reinterpret_cast<const Base*>(this)));
    const Flag same(Flag(this == reinterpret_cast<const Self*>(p.p)));
    return same.b ? k : 0;
  }
};

int no_throw() noexcept { return 0; }

int main() {
  int m = 1, d = 2;
  const md both(month(static_cast<unsigned>(m)), day(static_cast<unsigned>(d)));
  if (both.s != 3) return 1;
  md one(month(static_cast<unsigned>(m)));
  if (one.s != 1) return 2;
  md sized(month(sizeof m));
  if (sized.s != sizeof(int)) return 3;
  md aligned(month(alignof(double)));
  if (aligned.s != alignof(double)) return 4;

  const Derived object;
  const Base* base = &object;
  Ptr cast(Ptr(static_cast<const Derived*>(base)));
  if (cast.p != base) return 5;
  Ptr unqualified(Ptr(const_cast<Base*>(base)));
  if (unqualified.p->n != 9) return 6;

  Count allocated(Count(new int(7)));
  if (allocated.n != 7) return 7;
  Flag nothrow(Flag(noexcept(no_throw())));
  if (!nothrow.b) return 8;
  Flag negated(Flag(!m));
  if (negated.b) return 9;
  return Self{}.own() == 4 ? 0 : 10;
}
