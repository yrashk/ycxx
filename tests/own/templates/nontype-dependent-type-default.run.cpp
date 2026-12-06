// CHECKS: kind converted holder
#include "../coverage-checks.h"
// #2481, [temp.param]/16, [temp.arg.nontype]/1, [temp.deduct.general]/5: a default that does not
// depend on the template parameters, for a non-type parameter whose type does. It is converted to
// the substituted type; a type that cannot be formed removes the candidate (SFINAE).
// EXIT: 0
template <bool B, class T = void> struct enable_if {};
template <class T> struct enable_if<true, T> { using type = T; };
template <bool B, class T = void> using enable_if_t = typename enable_if<B, T>::type;
template <class T> struct id { using type = T; };
template <class T> using id_t = typename id<T>::type;
template <class T> inline constexpr bool integral = false;
template <> inline constexpr bool integral<int> = true;
template <> inline constexpr bool integral<long> = true;

template <class T, enable_if_t<integral<T>, int> = 0>
constexpr int kind(T) { return 1; }
template <class T, enable_if_t<!integral<T>, int> = 0>
constexpr int kind(T) { return 2; }

template <class T, enable_if_t<integral<T>, int>* = nullptr>
constexpr int pointer_kind(T) { return 3; }
template <class T, enable_if_t<!integral<T>, int>* = nullptr>
constexpr int pointer_kind(T) { return 4; }

// The default converts to the parameter's own type.
template <class T, T N = 300>
constexpr T converted(T) { return N; }
template <class T, id_t<T> N = 7>
constexpr T through_alias(T) { return N; }

// A class template's default, too.
template <class T, T N = 5> struct holder { static constexpr T value = N; };
template <class T, enable_if_t<integral<T>, int> = 0> struct only_integral { static constexpr int value = 1; };

static_assert(kind(1) == 1 && kind(2L) == 1 && kind(1.0) == 2);
static_assert(pointer_kind(1) == 3 && pointer_kind(1.0) == 4);
static_assert(converted(1L) == 300 && converted(short(1)) == 300);
static_assert(through_alias(1) == 7);
static_assert(holder<long>::value == 5 && holder<char>::value == 5);
static_assert(only_integral<int>::value == 1);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("kind", (kind(3) != 1 || kind(2.5f) != 2) ? true : false);
  checks.fail_if("converted", (converted(0u) != 300u || through_alias(2L) != 7) ? true : false);
  const int final_status = holder<int>::value == 5 ? 0 : 3;
  checks.check("holder", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
