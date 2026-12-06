// CHECKS: one count-2 count-0 both
#include "../coverage-checks.h"
// #2509: a parameter whose template parameters all sit in non-deduced contexts inside a
// template-id takes no part in deduction ([temp.deduct.call]/1, [temp.deduct.type]/5). Its
// argument converts during overload resolution instead, as `std::format_string<Args...>` does.
// EXIT: 0
template <class T> struct ti { using type = T; };
template <class T> using ti_t = typename ti<T>::type;

template <class A> struct fs { fs(const char*) {} };
template <class A> int one(fs<typename ti<A>::type>, A) { return 1; }

template <class C, class... A> struct fstr {
  const C* s;
  consteval fstr(const C* p) : s(p) {}
};
template <class... A> using format_string = fstr<char, ti_t<A>...>;
template <class... A> int count(format_string<A...>, A&&...) { return sizeof...(A); }

// A parameter that names A directly still deduces it beside the non-deduced one.
template <class A> struct box { A v; };
template <class A> int both(box<A> b, fs<ti_t<A>>) { return b.v; }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("one", (one("{}", 1) != 1) ? true : false);
  checks.fail_if("count-2", (count("{} {}", 1, 'x') != 2) ? true : false);
  checks.fail_if("count-0", (count("") != 0) ? true : false);  // an empty pack (#2518)
  checks.fail_if("both", (both(box<int>{4}, "") != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
