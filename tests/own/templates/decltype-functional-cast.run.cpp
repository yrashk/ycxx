// [expr.type.conv]: a decltype-specifier supports both forms of functional cast.
template<int N> struct Constant { static constexpr int value = N; };
template<class T> struct Type { using type = T; };

constexpr int n = 3;
static_assert(decltype(n)(4) == 4);
static_assert(decltype(n){5} == 5);
static_assert(Constant<decltype(n)(3)>::value == 3);
static_assert(Constant<decltype(n){3}>::value == 3);
static_assert(__is_same(Type<decltype(1)(int)>::type, int(int)));
static_assert(__is_same(Type<decltype(1) (&)[3]>::type, int (&)[3]));

template<class T> constexpr auto zero(T v) { return decltype(v * v){}; }
struct Token { static constexpr int value = 17; };
static_assert(decltype(Token{})::value == 17);

int main() {
  int evaluations = 0;
  decltype(0)(++evaluations);
  decltype(0){++evaluations};
  decltype(0)(declared) = 8;
  int list_initialized(decltype(0){7});
  int paren_initialized(decltype(0)(8));
  int operand = 6;
  int incremented(decltype(0)(++operand));
  int complemented(decltype(0)(~operand));
  int decremented(decltype(0)(--operand));
  int function(decltype(0)(int));
  static_assert(__is_same(decltype(&function), int (*)(int (*)(int))));
  return zero(1L) == 0 && declared == 8 && evaluations == 2 &&
         list_initialized == 7 && paren_initialized == 8 &&
         incremented == 7 && complemented == -8 && decremented == 6 ? 0 : 1;
}
