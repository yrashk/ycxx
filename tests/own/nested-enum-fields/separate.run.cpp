// CHECKS: r-lead reinterpret-cast-4 reinterpret-cast-12
#include "../coverage-checks.h"
// [class.mem.general], [dcl.enum], [dcl.meaning]
struct Record {
    char lead;
    enum Kind { first = 3, last = first + 4 };
    Kind a, b;
    int tail;
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    Record r;
    Record::Kind k = Record::last;
    r.lead = 1;
    r.a = Record::first;
    r.b = k;
    r.tail = 29;
    checks.fail_if("r-lead", (r.lead != 1 || r.a != 3 || r.b != 7 || r.tail != 29) ? true : false);
    checks.fail_if("reinterpret-cast-4", (reinterpret_cast<unsigned long>(&r.a) - reinterpret_cast<unsigned long>(&r) != 4 || reinterpret_cast<unsigned long>(&r.b) - reinterpret_cast<unsigned long>(&r) != 8) ? true : false);
    const int final_status = reinterpret_cast<unsigned long>(&r.tail) - reinterpret_cast<unsigned long>(&r) != 12 || sizeof(Record) != 16;
    checks.check("reinterpret-cast-12", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
