// [class.base.init], [basic.life]/1, [class.cdtor]: a member's lifetime begins when its
// initialization completes, so a later mem-initializer, a default member initializer and the
// constructor body can read it while the enclosing object is under construction (#1870).
struct Scalar { int a; int n; constexpr Scalar(int k) : a{k}, n(a) {} };
constexpr Scalar scalar(4);
static_assert(scalar.n == 4);
constexpr int local_scalar() { Scalar s(4); return s.n; }
static_assert(local_scalar() == 4);

// The declaration order decides, not the order the mem-initializers are written in.
struct Reordered { int a; int n; constexpr Reordered(int k) : n(a + 1), a(k) {} };
static_assert(Reordered(4).n == 5);

struct Array { int a[2]; int n; constexpr Array(int k) : a{k, k + 1}, n(a[1]) {} };
constexpr Array array(4);
static_assert(array.n == 5);
constexpr int local_array() { Array a(4); return a.n; }
static_assert(local_array() == 5);

// The constructor body reads and assigns members, also of a const object.
struct Body { int a; int n; constexpr Body(int k) : a{k}, n(0) { n = a + 1; a = 0; } };
constexpr Body body(4);
static_assert(body.n == 5 && body.a == 0);
constexpr int const_local() { const Body b(4); return b.n + b.a; }
static_assert(const_local() == 5);

// Class members, bases and default member initializers.
struct Inner { int v; constexpr Inner(int x) : v(x) {} };
struct Outer { Inner a; int n; constexpr Outer(int k) : a(k), n(a.v * 2) {} };
static_assert(Outer(4).n == 8);
struct Base { int b; constexpr Base(int x) : b(x) {} };
struct Derived : Base { int n; constexpr Derived(int k) : Base(k), n(b + 1) {} };
static_assert(Derived(4).n == 5);
struct Default { int a; int n = a * 3; constexpr Default(int k) : a(k) {} };
static_assert(Default(4).n == 12);

// A member function called from a mem-initializer reads the members initialized before.
struct Call {
  int a;
  int n;
  constexpr Call(int k) : a(k), n(get()) {}
  constexpr int get() const { return a + 2; }
};
static_assert(Call(4).n == 6);

// A constructor body that calls a member function, which reads a copied member (#1870's
// reduction of the playground calculator's parser).
struct Text { const char* data; int size; };
struct Lexer { constexpr explicit Lexer(Text s) : src(s) {} Text src; int pos = 0; };
struct Arena { int nodes[4]; int size = 0; };
struct Parser {
  constexpr Parser(Text s, Arena& a) : lex_(s), ast_(a) { advance(); }
  constexpr void advance() { cur_ = lex_.src.data[lex_.pos++]; ast_.nodes[ast_.size++] = cur_; }
  Lexer lex_;
  Arena& ast_;
  char cur_ = 0;
};
constexpr int parse() { Arena a; Parser p(Text{"ab", 2}, a); p.advance(); return p.cur_ * 1000 + a.nodes[0] + a.size; }
static_assert(parse() == 'b' * 1000 + 'a' + 2);

int main() {}
