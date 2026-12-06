// CHECKS: a-m-copies c-copies h1-m-v e1-m-0-moves f1-m-copies t-kind g-m-moves
#include "../../coverage-checks.h"
// The implicit move assignment ([class.copy.assign]/4, /12, #360): declared when the class has no
// user-declared copy or move constructor, copy assignment or destructor, it move-assigns each
// base and member; an rvalue selects it over the copy.
struct Counted {
  int copies = 0, moves = 0;
  Counted() = default;
  Counted(const Counted&) = default;
  Counted(Counted&&) = default;
  Counted& operator=(const Counted&) {
    ++copies;
    return *this;
  }
  Counted& operator=(Counted&&) {
    ++moves;
    return *this;
  }
};
struct MoveOnly {
  int v = 0;
  MoveOnly() = default;
  MoveOnly(MoveOnly&&) = default;
  MoveOnly& operator=(MoveOnly&& o) {
    v = o.v + 1;
    return *this;
  }
};
template <class T> T&& move(T& t) { return static_cast<T&&>(t); }

struct Member { Counted m; };
struct Base : Counted { int k = 0; };
struct Holder { MoveOnly m; };
struct Elements { Counted m[2]; };
// A user-declared destructor suppresses the implicit move: an rvalue copies.
struct Destructor { Counted m; ~Destructor() = default; };

// A member whose copy assignment is defaulted, assigned from a prvalue (a `std::string_view`).
struct View {
  const char* p = nullptr;
  unsigned long n = 0;
  constexpr View() = default;
  constexpr View(const char* s) : p(s), n(1) {}
  constexpr View(const View&) noexcept = default;
  constexpr View& operator=(const View&) noexcept = default;
};
struct Token { int kind = 0; View text; };

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Member a, b;
  a = b;
  a = move(b);
  a = Member{};
  checks.fail_if("a-m-copies", (a.m.copies != 1 || a.m.moves != 2) ? true : false);
  Base c, d;
  c = d;
  c = move(d);
  checks.fail_if("c-copies", (c.copies != 1 || c.moves != 1) ? true : false);
  Holder h1, h2;
  h2.m.v = 4;
  h1 = move(h2);
  checks.fail_if("h1-m-v", (h1.m.v != 5) ? true : false);
  Elements e1, e2;
  e1 = move(e2);
  checks.fail_if("e1-m-0-moves", (e1.m[0].moves != 1 || e1.m[1].moves != 1 || e1.m[0].copies != 0) ? true : false);
  Destructor f1, f2;
  f1 = move(f2);
  checks.fail_if("f1-m-copies", (f1.m.copies != 1 || f1.m.moves != 0) ? true : false);
  Token t;
  t = Token{1, "x"};
  Token u;
  u = t;
  checks.fail_if("t-kind", (t.kind != 1 || u.text.n != 1) ? true : false);
  // `x = {…}` initializes the operator's parameter from the list ([expr.assign]/9).
  Member g;
  g = {};
  g = {Counted{}};
  checks.fail_if("g-m-moves", (g.m.moves != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
