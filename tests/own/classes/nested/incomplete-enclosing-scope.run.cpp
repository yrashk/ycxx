// CHECKS: item-record-2 item-qualified item-unqualified
#include "../../coverage-checks.h"
// #1216 [class.nest]/1, [basic.scope.class]/1, [basic.lookup.unqual]/2–4,
// [class.member.lookup]/3–6, [class.mem.general]/10–11, [expr.prim.id.general]/2,4.
namespace model {
using Record = unsigned char[1];
struct Base { using Record = unsigned char[3]; };
int tag() { return 5; }

struct Outer : Base {
    static int tag();
    struct Inner {
        Record record;
        static constexpr auto qualified = &Outer::tag;
        static constexpr auto unqualified = &tag;
    };
};

int Outer::tag() { return 17; }
}

static_assert(sizeof(model::Outer::Inner::record) == 3);

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    const model::Outer::Inner item{{1, 2, 3}};
    checks.check("item-record-2", bool(item.record[2] == 3));
    checks.check("item-qualified", bool(item.qualified() == 17));
    checks.check("item-unqualified", bool(item.unqualified() == 17));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
