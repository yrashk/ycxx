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
  return zero(1L) == 0 && declared == 8 && evaluations == 2 ? 0 : 1;
}
