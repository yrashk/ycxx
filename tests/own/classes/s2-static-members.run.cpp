// CHECKS: a-take d-take a-number ticket-issued a-issued d-available d-take-101 b-issued arr
#include "../coverage-checks.h"
// δ s2 (#86): static data members with an out-of-class definition, `static constexpr` members,
// static member functions called as `S::f()` and through an object, static members used
// from non-static member functions, one static shared by all objects
// ([class.static], [class.static.data], [class.static.mfct]).
// EXIT: 0
struct Ticket {
  static int issued;
  static constexpr int limit = 3;
  static const int base = 100;
  int number;

  static bool available() { return issued < limit; }
  static int next() { return base + issued++; }
  bool take() {
    if (!available()) return false;
    number = next();
    return true;
  }
};

int Ticket::issued = 0;

static_assert(Ticket::limit == 3);

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  Ticket a, b, c, d;
  checks.fail_if("a-take", (!a.take() || !b.take() || !c.take()) ? true : false);
  checks.fail_if("d-take", (d.take()) ? true : false);
  checks.fail_if("a-number", (a.number != 100 || c.number != 102) ? true : false);
  checks.fail_if("ticket-issued", (Ticket::issued != 3) ? true : false);
  checks.fail_if("a-issued", (a.issued != 3) ? true : false);  // the same object through any instance
  Ticket::issued = 1;
  checks.fail_if("d-available", (!d.available() || !Ticket::available()) ? true : false);
  checks.fail_if("d-take-101", (!d.take() || d.number != 101) ? true : false);
  int* p = &Ticket::issued;
  *p = 0;
  checks.fail_if("b-issued", (b.issued != 0) ? true : false);
  int arr[Ticket::limit] = {};
  checks.fail_if("arr", (arr[Ticket::limit - 1] != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
