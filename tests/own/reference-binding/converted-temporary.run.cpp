// CHECKS: from-literal picked-literal pick widen i-value d pointer from-function-n h-last
// CHECKS: h-last-c destroyed picked-template text by-text constructed
#include "../coverage-checks.h"
// #2129 [dcl.init.ref]/5.4.1, /5.4.2: an rvalue reference binds to the temporary that an lvalue
// of a type that is not reference-related converts to. [over.ics.rank]/3.2.3: that binding of an
// rvalue reference is better than a const lvalue reference's, for a class template specialization
// too.
// EXIT: 0
int constructed, destroyed;

struct S {
  int n;
  S(const char* s) : n(s[0]) { ++constructed; }
  S(const S& other) : n(other.n) { ++constructed; }
  ~S() { ++destroyed; }
};
struct Source {
  int n;
  operator S() const { return S("b"); }
};

int take(S&& s) { return s.n; }
int pick(const S&) { return 1; }
int pick(S&&) { return 2; }
template <class T> int pick_member(const T&) { return 1; }
template <class T> int pick_member(T&&) { return 2; }
long widen(long&& v) { return v + 1; }
int pointer(const void*&& p) { return p != nullptr; }

// A class template specialization's converting constructor, beside a constructor template.
template <class C> struct Text {
  int n;
  Text(const C* s) : n(s[0]) {}
  template <class T> explicit Text(const T&, int) : n(0) {}
};
int pick_text(const Text<char>& t) { return t.n; }
int pick_text(Text<char>&& t) { return -t.n; }
int text_or_long(const Text<char>&) { return 1; }
int text_or_long(long) { return 2; }

struct Holder {
  int last = 0;
  void push(const S& s) { last = s.n; }
  void push(S&& s) { last = -s.n; }
};

using Coverage = ycxx_test::Checks<15>;

static int exercise(Coverage& checks) {
  const char* p = "a";
  // Each call's temporary is created unconditionally, one full-expression each.
  const int from_literal = take("a");
  const int from_pointer = take(p);
  checks.fail_if("from-literal", (from_literal != 'a' || from_pointer != 'a') ? true : false);
  const int picked_literal = pick("a");
  const int picked_pointer = pick(p);
  checks.fail_if("picked-literal", (picked_literal != 2 || picked_pointer != 2) ? true : false);
  S s("c");
  checks.fail_if("pick", (pick(s) != 1 || pick(static_cast<S&&>(s)) != 2) ? true : false);
  int i = 41;
  checks.fail_if("widen", (widen(i) != 42) ? true : false);
  long&& converted = i;
  converted = 7;
  checks.fail_if("i-value", (i != 41) ? true : false);
  double&& d = i;
  checks.fail_if("d", (d != 41.0) ? true : false);
  checks.fail_if("pointer", (pointer(p) != 1) ? true : false);
  Source source{0};
  S&& from_function = source;
  checks.fail_if("from-function-n", (from_function.n != 'b') ? true : false);
  Holder h;
  h.push("d");
  checks.fail_if("h-last", (h.last != -'d') ? true : false);
  h.push(s);
  checks.fail_if("h-last-c", (h.last != 'c') ? true : false);
  {
    const int before = destroyed;
    S&& extended = "e";
    checks.fail_if("destroyed", (destroyed != before || extended.n != 'e') ? true : false);
  }
  const int picked_template = pick_member(p);
  checks.fail_if("picked-template", (picked_template != 2) ? true : false);
  const int text = pick_text("t");
  checks.fail_if("text", (text != -'t') ? true : false);
  const int by_text = text_or_long("t");
  checks.fail_if("by-text", (by_text != 1 || text_or_long(5) != 2) ? true : false);
  const int final_status = constructed - destroyed == 2 ? 0 : 15;
  checks.check("constructed", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
