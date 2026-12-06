// CHECKS: n-get sv
#include "../coverage-checks.h"
// A nested class defined after its enclosing class declares a constructor still names the
// enclosing class by its injected-class-name: a constructor has no name ([class.ctor.general]/1,
// [class.pre]/2, [class.nest], #1853). The libycxx form is `basic_string_view::__char_set`.
struct B {
  int v;
  B(int x) : v(x) {}
  struct N {
    const B& s;
    const B* p;
    explicit N(const B& set) : s(set), p(&set) {}
    const B* get() const { return p; }
    int twice() const { B copy = s; return copy.v + p->v; }
  };
};

template <class C> class sv {
public:
  const C* data;
  unsigned long size;
  constexpr sv(const C* d, unsigned long n) : data(d), size(n) {}
  template <class R> constexpr explicit sv(R&& r) : data(r.data), size(r.size) {}
  constexpr unsigned long find_first_of(sv set) const noexcept { return scan(set, true); }

private:
  struct char_set {
    const sv& s;
    constexpr explicit char_set(const sv& set) : s(set) {}
    constexpr bool contains(C c) const noexcept {
      for (unsigned long i = 0; i < s.size; ++i)
        if (s.data[i] == c) return true;
      return false;
    }
  };
  constexpr unsigned long scan(sv set, bool want) const noexcept {
    const char_set cs(set);
    for (unsigned long i = 0; i < size; ++i)
      if (cs.contains(data[i]) == want) return i;
    return ~0ul;
  }
};


using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  B b(3);
  B::N n(b);
  checks.fail_if("n-get", (n.get() != &b || n.twice() != 6) ? true : false);
  const int final_status = sv<char>("abc", 3).find_first_of(sv<char>("c", 1)) == 2 ? 0 : 2;
  checks.check("sv", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
// EXIT: 0
