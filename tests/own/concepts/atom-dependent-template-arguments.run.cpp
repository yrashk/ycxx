// CHECKS: wrapper-like holder size-class pick
#include "../coverage-checks.h"
// #209, #2095: an atomic constraint is read again with its arguments bound when its satisfaction is
// checked ([temp.constr.atomic]/3), so a value-dependent template argument in it needs no
// dependent form where the concept is defined: functional casts of a type parameter, named casts,
// sizeof, and member calls on a variable template specialization ([temp.dep.constexpr]).
// `<span>`'s constexpr-wrapper-like and `<stop_token>`'s unstoppable_token have these shapes.
template<bool B> struct bc { static constexpr bool value = B; };

struct W {
  static constexpr int value = 3;
  constexpr int get() const { return 3; }
  friend constexpr bool operator==(W, int v) { return v == 3; }
};
struct Z {
  static constexpr int value = 4;
  constexpr int get() const { return 0; }
  friend constexpr bool operator==(Z, int) { return false; }
};

// constexpr-wrapper-like ([span.syn]): a value-initialized T compares equal to T::value.
template<class T>
concept WrapperLike = bc<T() == T::value>::value && bc<static_cast<int>(T().get()) == 3>::value;
static_assert(WrapperLike<W>);
static_assert(!WrapperLike<Z>);

template<class T> concept Big = bc<(sizeof(T) > 2)>::value;
static_assert(Big<int> && !Big<char>);

template<class T> concept Braced = bc<(T{} == T::value)>::value;
static_assert(Braced<W> && !Braced<Z>);

// unstoppable_token's shape: a member call on a variable template specialization in a nested
// requirement of a requires-expression.
struct Tok { constexpr bool stop_possible() const { return false; } };
struct Stoppable { constexpr bool stop_possible() const { return true; } };
template<class T> inline constexpr T unknown{};
template<class T>
concept Unstoppable = requires { requires bc<(!unknown<T>.stop_possible())>::value; };
static_assert(Unstoppable<Tok>);
static_assert(!Unstoppable<Stoppable>);

// In a requires-clause, and chosen by overload resolution.
template<class T> requires bc<(T() == T::value)>::value constexpr int pick(T) { return 1; }
template<class T> constexpr int pick(T) { return 2; }
static_assert(pick(W{}) == 1 && pick(Z{}) == 2);

// Emitted specializations whose clauses differ only in such an argument have distinct symbols.
template<class T> requires bc<(sizeof(T) > 2)>::value int size_class(T) { return 10; }
template<class T> requires bc<(sizeof(T) <= 2)>::value int size_class(T) { return 20; }

template<class T> struct Holder { static constexpr int n = 0; };
template<class T> requires Unstoppable<T> struct Holder<T> { static constexpr int n = 1; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("wrapper-like", (!WrapperLike<W> || WrapperLike<Z>) ? true : false);
  checks.fail_if("holder", (Holder<Tok>::n != 1 || Holder<Stoppable>::n != 0) ? true : false);
  checks.fail_if("size-class", (size_class(1) != 10 || size_class('a') != 20) ? true : false);
  const int final_status = pick(W{}) + pick(Z{}) - 3;
  checks.check("pick", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
