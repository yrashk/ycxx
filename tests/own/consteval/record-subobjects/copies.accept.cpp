// [class.copy.ctor], [class.copy.assign], [class.base.init], [expr.call], [expr.const]: a record
// copy-initialized or assigned from an lvalue that is a subobject or a stored constant (#2033).
struct Text { const char* data; int size; };

// A mem-initializer copies a record parameter into a member.
struct Lexer {
  constexpr explicit Lexer(Text s) : src(s) {}
  Text src;
};
constexpr int by_member() { return Lexer(Text{"ab", 2}).src.size; }
static_assert(by_member() == 2);

// A record member of a constexpr array element, passed by value.
struct Keyword { Text spelling; int kind; };
constexpr Keyword keywords[] = {{{"let", 3}, 1}, {{"while", 5}, 2}};
constexpr int size_of(Text t) { return t.size; }
constexpr int total() {
  int n = 0;
  for (const Keyword& k : keywords) n += size_of(k.spelling);
  return n;
}
static_assert(total() == 8);
static_assert(keywords[1].spelling.data[4] == 'e');

// Copies from and into members, elements and bases of automatic objects.
struct Pair { int a, b; };
struct Base { Pair p; };
struct Holder : Base { Pair pairs[2]; int tail; };
constexpr int copies() {
  Holder h{{{1, 2}}, {{3, 4}, {5, 6}}, 7};
  Pair first = h.pairs[0];        // from an element
  Pair inner = h.p;               // from a base's member
  Base base = h;                  // from a base subobject
  h.pairs[1] = first;             // into an element
  h.p = Pair{8, 9};               // into a member from a prvalue
  Holder other = h;               // a whole object with bases
  other.pairs[0].a = 10;
  return first.a + inner.b * 10 + base.p.a * 100 + h.pairs[1].b * 1000 + other.p.a * 10000 +
         other.pairs[0].a * 100000 + h.pairs[0].a * 1000000;
}
static_assert(copies() == 4084123);

// An array member is copied with its record.
struct Row { int cells[3]; };
struct Grid { Row rows[2]; };
constexpr int row_copy() {
  Grid g{{{{1, 2, 3}}, {{4, 5, 6}}}};
  Row r = g.rows[1];
  g.rows[0] = r;
  r.cells[0] = 9;
  return g.rows[0].cells[0] * 10 + r.cells[0];
}
static_assert(row_copy() == 49);
