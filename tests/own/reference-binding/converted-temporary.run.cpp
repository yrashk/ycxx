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

int main() {
  const char* p = "a";
  // Each call's temporary is created unconditionally, one full-expression each.
  const int from_literal = take("a");
  const int from_pointer = take(p);
  if (from_literal != 'a' || from_pointer != 'a') return 1;
  const int picked_literal = pick("a");
  const int picked_pointer = pick(p);
  if (picked_literal != 2 || picked_pointer != 2) return 2;
  S s("c");
  if (pick(s) != 1 || pick(static_cast<S&&>(s)) != 2) return 3;
  int i = 41;
  if (widen(i) != 42) return 4;
  long&& converted = i;
  converted = 7;
  if (i != 41) return 5;
  double&& d = i;
  if (d != 41.0) return 6;
  if (pointer(p) != 1) return 7;
  Source source{0};
  S&& from_function = source;
  if (from_function.n != 'b') return 8;
  Holder h;
  h.push("d");
  if (h.last != -'d') return 9;
  h.push(s);
  if (h.last != 'c') return 10;
  {
    const int before = destroyed;
    S&& extended = "e";
    if (destroyed != before || extended.n != 'e') return 11;
  }
  const int picked_template = pick_member(p);
  if (picked_template != 2) return 12;
  const int text = pick_text("t");
  if (text != -'t') return 13;
  const int by_text = text_or_long("t");
  if (by_text != 1 || text_or_long(5) != 2) return 14;
  return constructed - destroyed == 2 ? 0 : 15;
}
