// [class.base.init]: delegating constructors targeting implicit or explicitly defaulted
// copy, move, and default constructors (both trivial and non-trivial), at runtime and constexpr.
struct TrivialDate {
  int y;
  int m;
  int d;

  constexpr TrivialDate(int yy, int mm, int dd) noexcept : y(yy), m(mm), d(dd) {}
  static constexpr TrivialDate from_days(int n) noexcept { return TrivialDate{2000 + n, 1 + n, 10 + n}; }

  // Delegates to implicit trivial copy ctor from prvalue (chrono year_month_day shape).
  constexpr explicit TrivialDate(int days) noexcept : TrivialDate(from_days(days)) {}
  // Delegates to implicit trivial copy ctor from lvalue.
  constexpr TrivialDate(const TrivialDate& o, int tag) noexcept : TrivialDate(o) { d += tag; }
};

struct DefaultedTrivial {
  int x;
  int y;

  constexpr DefaultedTrivial() = default;
  constexpr DefaultedTrivial(const DefaultedTrivial&) = default;
  constexpr DefaultedTrivial(DefaultedTrivial&&) = default;

  // Value-initializes trivial members via defaulted default ctor.
  constexpr explicit DefaultedTrivial(int add) : DefaultedTrivial() { x += add; }
  // Delegates to explicitly defaulted trivial copy ctor.
  constexpr DefaultedTrivial(const DefaultedTrivial& o, int add) : DefaultedTrivial(o) { y += add; }
  // Delegates to explicitly defaulted trivial move ctor.
  constexpr DefaultedTrivial(DefaultedTrivial&& o, int add, int) : DefaultedTrivial(static_cast<DefaultedTrivial&&>(o)) {
    x += add;
  }
};

struct NonTrivialMember {
  int v;
  constexpr NonTrivialMember() : v(7) {}
  constexpr NonTrivialMember(int x) : v(x) {}
  constexpr NonTrivialMember(const NonTrivialMember& o) : v(o.v + 1) {}
};

struct DefaultedNonTrivial {
  NonTrivialMember m;
  int extra = 0;

  constexpr DefaultedNonTrivial() = default;
  constexpr DefaultedNonTrivial(const DefaultedNonTrivial&) = default;

  constexpr explicit DefaultedNonTrivial(int tag) : DefaultedNonTrivial() { extra = tag; }
  constexpr DefaultedNonTrivial(const DefaultedNonTrivial& o, int tag) : DefaultedNonTrivial(o) { extra += tag; }
};

constexpr int test_const() {
  TrivialDate d1(5);
  if (d1.y != 2005 || d1.m != 6 || d1.d != 15) return 1;
  TrivialDate d2(d1, 3);
  if (d2.y != 2005 || d2.m != 6 || d2.d != 18) return 2;

  DefaultedTrivial t1(4);
  if (t1.x != 4 || t1.y != 0) return 3;
  DefaultedTrivial t2(t1, 9);
  if (t2.x != 4 || t2.y != 9) return 4;
  DefaultedTrivial t3(DefaultedTrivial{t2}, 6, 0);
  if (t3.x != 10 || t3.y != 9) return 5;

  return 0;
}
static_assert(test_const() == 0);

int main() {
  volatile int five = 5;
  TrivialDate d1(five);
  if (d1.y != 2005 || d1.m != 6 || d1.d != 15) return 1;
  TrivialDate d2(d1, 3);
  if (d2.y != 2005 || d2.m != 6 || d2.d != 18) return 2;

  DefaultedTrivial t1(five);
  if (t1.x != 5 || t1.y != 0) return 3;
  DefaultedTrivial t2(t1, 9);
  if (t2.x != 5 || t2.y != 9) return 4;
  DefaultedTrivial t3(DefaultedTrivial{t2}, 6, 0);
  if (t3.x != 11 || t3.y != 9) return 5;

  DefaultedNonTrivial n1(five);
  if (n1.m.v != 7 || n1.extra != 5) return 6;
  DefaultedNonTrivial n2(n1, 4);
  if (n2.m.v != 8 || n2.extra != 9) return 7;

  return 0;
}
