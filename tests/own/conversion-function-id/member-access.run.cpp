// #1770: a member access naming a conversion function by its conversion-function-id,
// `object.operator T()` ([class.conv.fct], [expr.ref]), including a `::`-qualified template-id
// in a requires-expression (libycxx's [string.view.cons]/12.5 check, string_view.hpp:25).
// EXIT: 0
namespace std { template <class C> struct bsv { const C* p; }; }

template <class D, class C>
concept has_view = requires(D& d) { d.operator ::std::bsv<C>(); };

struct Text {
  const char* p;
  operator std::bsv<char>() const { return {p}; }
};
struct Number {
  operator int() const { return 7; }
  explicit operator long() const { return 8; }
  operator const int*() const { return nullptr; }
};
struct Derived : Number {};

static_assert(has_view<Text, char>);
static_assert(!has_view<Text, wchar_t>);
static_assert(!has_view<int, char>);
static_assert(!has_view<Number, char>);

int main() {
  const char* s = "ab";
  Text t{s};
  Number n;
  Derived d;
  const Number* p = &n;
  if (t.operator std::bsv<char>().p != s) return 1;
  if (n.operator int() != 7 || n.operator long() != 8 || n.operator const int*() != nullptr) return 2;
  if (p->operator int() != 7 || d.operator int() != 7) return 3;
  return 0;
}
