// CHECKS: table-sizeof table-3 table-sizeof-2
#include "../coverage-checks.h"
// Local classes (#117), spec-only: an immediately-invoked lambda returning a local aggregate
// initializes a static constexpr auto data member of a class template; each specialization's
// lambda has its own local class ([expr.prim.lambda], [class.local], [class.static.data],
// [temp.inst]).
template <class T> struct Table {
  static constexpr auto info = [] {
    struct Info {
      int size;
      T scale;
    };
    return Info{static_cast<int>(sizeof(T)), T(3)};
  }();
};

static_assert(Table<char>::info.size == 1);
static_assert(Table<double>::info.scale == 3.0);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("table-sizeof", (Table<int>::info.size != sizeof(int)) ? true : false);
  checks.fail_if("table-3", (Table<int>::info.scale != 3) ? true : false);
  checks.fail_if("table-sizeof-2", (Table<long long>::info.size != sizeof(long long)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
