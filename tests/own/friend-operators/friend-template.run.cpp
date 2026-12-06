// CHECKS: l-get-20 l-get-51 l-get-55 l-get-1055 l-value w-v q-v w-value n-result a-value
#include "../coverage-checks.h"
// #1178, [temp.friend]/1, [temp.friend]/4, [over.match.best]: friend function templates defined in
// a class and in a class template, found only by argument-dependent lookup.
// EXIT: 0
namespace n {
class Log {
    int sum = 0;

public:
    constexpr int get() const { return sum; }
    template <class T> friend constexpr Log& operator<<=(Log& l, const T& t) { l.sum += int(t) * 10; return l; }
    friend constexpr Log& operator<<=(Log& l, char) { l.sum += 1; return l; }
    template <class T> friend constexpr Log& operator+=(Log& l, T* p) { l.sum += *p; return l; }
    template <class T> friend constexpr Log& operator+=(Log& l, T) { l.sum += 1000; return l; }
    template <int N> friend constexpr int operator-=(Log&, const int (&)[N]) { return N; }
};

template <class T>
struct Wrap {
    T v;
    template <class U> friend constexpr Wrap& operator+=(Wrap& a, const Wrap<U>& b) { a.v += T(b.v); return a; }
    template <class U> friend constexpr Wrap& operator*=(Wrap& a, U u) { a.v *= T(u); return a; }
};

struct Any {
    template <class T> friend constexpr int operator~(const T&) { return sizeof(T) + 40; }
    template <class T> friend constexpr int operator++(T&&) { return __is_same(T, T&) ? 1 : 2; }
};
struct Derived : Any { char pad[3]; };
}

using Coverage = ycxx_test::Checks<10>;

constexpr int check(Coverage* checks = nullptr) {
    n::Log l;
    l <<= 2;
    if (Coverage::fail_if(checks, "l-get-20", bool(l.get() != 20)) && !checks) return 1;
    (l <<= 'c') <<= 3L;
    if (Coverage::fail_if(checks, "l-get-51", bool(l.get() != 51)) && !checks) return 2;
    int i = 4;
    l += &i;
    if (Coverage::fail_if(checks, "l-get-55", bool(l.get() != 55)) && !checks) return 3;
    l += i;
    if (Coverage::fail_if(checks, "l-get-1055", bool(l.get() != 1055)) && !checks) return 4;
    int arr[6] = {};
    if (Coverage::fail_if(checks, "l-value", bool((l -= arr) != 6)) && !checks) return 5;

    n::Wrap<int> w{2};
    n::Wrap<long> q{5};
    (w += q) += w;
    if (Coverage::fail_if(checks, "w-v", bool(w.v != 14)) && !checks) return 6;
    q += w;
    if (Coverage::fail_if(checks, "q-v", bool(q.v != 19)) && !checks) return 7;
    if (Coverage::fail_if(checks, "w-value", bool(((w *= 2) *= 1.0).v != 28)) && !checks) return 8;

    if (Coverage::fail_if(checks, "n-result", bool(~n::Any{} != 41 || ~n::Derived{} != 43)) && !checks) return 9;
    n::Any a;
    if (Coverage::fail_if(checks, "a-value", bool(++a != 1 || ++n::Any{} != 2)) && !checks) return 10;
    return 0;
}
int main() {
  Coverage checks;
  const int status = check(&checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
