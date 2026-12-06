// CHECKS: s-1 int-ext-tables
#include "../coverage-checks.h"
// [dcl.array], [temp.inst]/3, [temp.dep.constexpr]: a static data member of a class template whose
// array bound is value-dependent: `sizeof...(E) + 1`, a member constant folded over the pack, and
// a conditional. Each specialization evaluates the bound with its arguments (`<mdspan>`'s
// `__md_ext_tables`, #209).
// EXIT: 0
using size_t = decltype(sizeof 0);
inline constexpr size_t dynamic_extent = size_t(-1);

template <size_t R, size_t D> struct tables {
  size_t index[R + 1];
  size_t inv[D + 1];
};
template <size_t D, size_t... E> consteval tables<sizeof...(E), D> make_tables() {
  tables<sizeof...(E), D> t{};
  const size_t statics[] = {E..., 0};
  size_t n = 0;
  for (size_t r = 0; r < sizeof...(E); ++r) {
    t.index[r] = n;
    if (statics[r] == dynamic_extent) t.inv[n++] = r;
  }
  t.index[sizeof...(E)] = n;
  return t;
}

template <size_t... E> struct ext_tables {
  static constexpr size_t rank_dynamic = ((E == dynamic_extent ? 1 : 0) + ... + 0);
  static constexpr size_t statics[sizeof...(E) + 1] = {E..., 0};
  static constexpr size_t dynamic[rank_dynamic + 1] = {};
  static constexpr int picked[sizeof...(E) > 2 ? 3 : 1] = {};
  static constexpr tables<sizeof...(E), rank_dynamic> tabs = make_tables<rank_dynamic, E...>();
};

using A = ext_tables<2, dynamic_extent, 3, dynamic_extent>;
static_assert(A::rank_dynamic == 2);
static_assert(sizeof(A::statics) == 5 * sizeof(size_t) && A::statics[2] == 3 && A::statics[4] == 0);
static_assert(sizeof(A::dynamic) == 3 * sizeof(size_t));
static_assert(sizeof(A::picked) == 3 * sizeof(int));
static_assert(A::tabs.inv[1] == 3 && A::tabs.index[4] == 2);
static_assert(sizeof(ext_tables<>::statics) == sizeof(size_t) && sizeof(ext_tables<>::picked) == sizeof(int));

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  const size_t* s = ext_tables<dynamic_extent, 5>::statics;
  checks.fail_if("s-1", (s[1] != 5 || s[2] != 0) ? true : false);
  const int final_status = int(ext_tables<dynamic_extent, 5>::tabs.index[2]) - 1;
  checks.check("int-ext-tables", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
