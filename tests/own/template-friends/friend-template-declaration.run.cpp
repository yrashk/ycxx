// CHECKS: ops-get same ops-use-facet ops-has-facet peek p-value
#include "../coverage-checks.h"
// [temp.friend]/1, [class.friend]/2: a friend declaration of a function template of the
// namespace, without a definition, in a class or in a class template's specialization, names the
// template the namespace declares with that head and signature ([temp.over.link]), before or after
// the class. Every specialization of it may name the class's private members.
namespace ops {
template <class... Ts>
class Box;
template <unsigned I, class... Ts>
constexpr const int& get(const Box<Ts...>&) noexcept;

template <class... Ts>
class Box {
    int v = 7;
    template <unsigned I, class... Us>
    friend constexpr const int& get(const Box<Us...>&) noexcept;
    template <class U>
    friend bool same(const Box<U>&, const Box<U>&);

public:
    constexpr Box() = default;
};

template <unsigned I, class... Ts>
constexpr const int& get(const Box<Ts...>& b) noexcept { return b.v; }
template <class U>
bool same(const Box<U>& a, const Box<U>& b) { return a.v == b.v; }

class Locale {
    int id = 4;
    template <class F>
    friend const F& use_facet(const Locale&);
    template <class F>
    friend bool has_facet(const Locale&) noexcept;
};

template <class F>
const F& use_facet(const Locale& l) { return l.id; }
template <class F>
bool has_facet(const Locale& l) noexcept { return l.id == 4; }

// A friend of a class template whose signature names the class's own parameter.
template <class T>
class Cell {
    T v = 2;
    template <class U>
    friend U peek(const Cell<T>&, U);
};

template <class U>
U peek(const Cell<int>& c, U u) { return U(c.v) + u; }
}

template <class T>
struct It {
    T v;
    template <class U>
    friend bool operator==(const It<U>&, const It<U>&);
};

template <class U>
bool operator==(const It<U>& a, const It<U>& b) { return a.v == b.v; }

static_assert(noexcept(ops::get<0>(ops::Box<int>{})));

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
    ops::Box<int, char> b;
    checks.fail_if("ops-get", (ops::get<0>(b) != 7) ? true : false);
    ops::Box<int> x, y;
    checks.fail_if("same", (!same(x, y)) ? true : false);
    ops::Locale l;
    checks.fail_if("ops-use-facet", (ops::use_facet<int>(l) != 4) ? true : false);
    checks.fail_if("ops-has-facet", (!ops::has_facet<int>(l)) ? true : false);
    checks.fail_if("peek", (peek(ops::Cell<int>{}, 1) != 3) ? true : false);
    It<int> p{1}, q{1};
    checks.fail_if("p-value", (!(p == q)) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
