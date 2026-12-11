// [class.temporary]/6.1: temporaries bound to reference members of braced aggregates
// (direct, copy-list, designated, nested braced/brace-elided, arrays, reference-to-aggregate,
// prvalue conditional, and lambda init-capture) persist for the lifetime of the aggregate.

int dtors = 0;

struct T {
  int v;
  constexpr T(int x) : v(x) {}
  constexpr ~T() {
    v = -999;
    if !consteval { ++dtors; }
  }
};

struct RefBox {
  const int& r;
};

struct RefTBox {
  const T& r;
};

struct RRefTBox {
  T&& r;
};

struct Outer {
  RefBox b;
};

struct Derived : RefBox {
  int extra;
};

constexpr int constexpr_agg_ref() {
  RefBox rb{T(42).v};
  return rb.r;
}
static_assert(constexpr_agg_ref() == 42);

int take_refbox(RefBox rb) { return rb.r; }
RefBox make_refbox(const int& x) { return RefBox{x}; }

int main() {
  // Direct, copy-list, and designated aggregate initialization.
  dtors = 0;
  {
    RefBox a{T(10).v};
    RefBox b = {T(20).v};
    RefBox c{.r = T(30).v};
    if (dtors != 0) return 1;
    if (a.r != 10 || b.r != 20 || c.r != 30) return 2;
  }
  if (dtors != 3) return 3;

  // Class reference member (non-conditional and prvalue conditional).
  dtors = 0;
  {
    RefTBox a{T(41)};
    RefTBox b{true ? T(1) : T(2)};
    RefTBox c{false ? T(1) : T(2)};
    RRefTBox d{true ? T(3) : T(4)};
    if (dtors != 0) return 4;
    if (a.r.v != 41 || b.r.v != 1 || c.r.v != 2 || d.r.v != 3) return 5;
  }
  if (dtors != 4) return 6;

  // Nested braced, brace-elided, base aggregate, and arrays of aggregates.
  dtors = 0;
  {
    Outer o1{{T(11).v}};
    Outer o2{T(22).v};
    Derived d{{T(33).v}, 7};
    RefBox arr[2] = {{T(4).v}, {T(5).v}};
    if (dtors != 0) return 7;
    if (o1.b.r != 11 || o2.b.r != 22 || d.r != 33 || d.extra != 7) return 8;
    if (arr[0].r != 4 || arr[1].r != 5) return 9;
  }
  if (dtors != 5) return 10;

  // Reference to braced aggregate and lambda init-capture.
  dtors = 0;
  {
    const RefBox& r1 = {T(15).v};
    const RefBox& r2 = RefBox{T(25).v};
    auto fn = [rb = RefBox{T(35).v}]() { return rb.r; };
    if (dtors != 0) return 11;
    if (r1.r != 15 || r2.r != 25 || fn() != 35) return 12;
  }
  if (dtors != 3) return 13;

  // Non-extending contexts: function argument, return, constructor mem-initializer.
  dtors = 0;
  if (take_refbox(RefBox{T(50).v}) != 50) return 14;
  if (dtors != 1) return 15;
  int x = 60;
  RefBox rb = make_refbox(x);
  if (rb.r != 60) return 16;

  return 0;
}
