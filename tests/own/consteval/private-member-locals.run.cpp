// #2530: a local of a class with private or protected data members and no user-declared
// constructor is default-initialized by its implicit constructor's default member initializers
// ([class.default.ctor]/4), and constant evaluation reads its fields ([expr.const]), as
// `std::format_string`'s check does with `std::formatter`'s private state.
// EXIT: 0
struct P { unsigned char len = 1; };

class Protected {
protected:
  P s_;
public:
  constexpr int get() { return s_.len; }
};
consteval int protected_member() { Protected x; return x.get(); }
static_assert(protected_member() == 1);

class Private {
  int v = 2;
  int w = v + 1;
public:
  constexpr void bump() { ++v; }
  constexpr int get() const { return v * 10 + w; }
};
consteval int private_members() { Private x; x.bump(); return x.get(); }
static_assert(private_members() == 33);

template <class C> class Formatter {
  C fill[4] = {C(' ')};
  unsigned char fill_len = 1;
  bool alt = false;
public:
  constexpr const C* parse(const C* p) { alt = *p == '#'; return alt ? p + 1 : p; }
  constexpr int state() const { return fill_len + (alt ? 10 : 0) + (fill[0] == ' ' ? 100 : 0); }
};
consteval int template_formatter() {
  Formatter<char> f;
  f.parse("#x");
  return f.state();
}
static_assert(template_formatter() == 111);

class Derived : Protected {
  int extra = 4;
public:
  constexpr int sum() { return get() + extra; }
};
consteval int private_base() { Derived d; return d.sum(); }
static_assert(private_base() == 5);

int main() {
  constexpr int at_compile_time = private_members();
  Private p;
  p.bump();
  return at_compile_time == p.get() ? 0 : 1;
}
