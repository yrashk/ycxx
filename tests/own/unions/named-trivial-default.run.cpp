// CHECKS: direct-fallback holder-storage-fallback constructions
#include "../coverage-checks.h"
// [class.default.ctor]/2–3: default initialization does not call a variant constructor.
// XFAIL: gcc GCC 16 still applies the older union constructor deletion rule.
// XFAIL: clang Clang 23 still applies the older union constructor deletion rule.
struct Deleted {
    Deleted() = delete;
};

int constructions = 0;

struct Observed {
    Observed() { ++constructions; }
};

union Storage {
    int fallback;
    Deleted inactive;
};

union WatchedStorage {
    int fallback;
    Observed inactive;
};

struct Holder {
    WatchedStorage storage;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Storage direct;
    Holder holder;
    direct.fallback = 31;
    holder.storage.fallback = 11;
    checks.check("direct-fallback", bool(direct.fallback == 31));
    checks.check("holder-storage-fallback", bool(holder.storage.fallback == 11));
    checks.check("constructions", bool(constructions == 0));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
