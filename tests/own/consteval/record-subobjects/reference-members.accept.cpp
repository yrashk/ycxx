// [expr.const], [dcl.init.ref], [class.base.init], [expr.ref]: a class with a reference member in
// constant evaluation (#1140).
struct V { int n; };
struct R {
  const V& s;
  constexpr explicit R(const V& v) : s(v) {}
};
constexpr int through_reference(V v) { const R r(v); return r.s.n; }
static_assert(through_reference(V{3}) == 3);

// A parser writing into its arena of records through a reference member (#1990's sample).
struct Node { int kind = 0; int next = -1; };
struct Arena { Node nodes[4]; int size = 0; };
struct Parser {
  constexpr Parser(Arena& a) : ast(a) {}
  constexpr int add(int k) { ast.nodes[ast.size].kind = k; return ast.size++; }
  Arena& ast;
};
constexpr int parse() { Arena a; Parser p(a); p.add(1); return p.add(2); }
static_assert(parse() == 1);
constexpr int arena_kind() { Arena a; Parser p(a); p.add(5); p.add(7); return a.nodes[1].kind * 10 + a.nodes[2].next; }
static_assert(arena_kind() == 69);

// An aggregate with a reference member, and a stored one bound to a namespace-scope object.
struct Ref { int& target; int step; };
constexpr int bump() { int v = 1; Ref r{v, 2}; r.target += r.step; return v; }
static_assert(bump() == 3);
constexpr int answer = 42;
struct CRef { const int& value; };
constexpr CRef stored{answer};
static_assert(stored.value == 42);
constexpr CRef make() { return CRef{answer}; }
constexpr CRef returned = make();
static_assert(&returned.value == &answer);
