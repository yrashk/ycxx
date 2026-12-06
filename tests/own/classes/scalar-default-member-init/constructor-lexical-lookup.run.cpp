// CHECKS: record-ordinary record-qualified record-associated record-incomplete record-enclosing
// CHECKS: record-constant record-body
#include "../../coverage-checks.h"
// [class.mem.general], [basic.lookup.unqual], [basic.lookup.qual], [basic.lookup.argdep]
namespace Earlier {
struct Arg {};
int pick(long) noexcept { return 2; }
int read(const Arg&) noexcept { return 3; }
}

namespace Incomplete {
struct Arg;
extern Arg argument;
int read(const Arg&) noexcept { return 4; }
}

namespace Settings {
int pick(long) noexcept { return 1; }
constexpr int folded(long) noexcept { return 6; }

struct Record {
  int ordinary = pick(0);
  int qualified = Earlier::pick(0);
  int associated = read(Earlier::Arg{});
  int incomplete = read(Incomplete::argument);
  int enclosing = read(*this);
  int constant = folded(0);
  int body = 0;

  Record() noexcept;
  friend int read(Record&) noexcept { return 5; }
};

int pick(int) noexcept { return 7; }
constexpr int folded(int) noexcept { return 100; }
}

namespace Earlier {
int pick(int) noexcept { return 100; }
int read(Arg&&) noexcept { return 100; }
}

namespace Incomplete {
struct Arg { friend int read(Arg&) noexcept { return 100; } };
Arg argument;
}

Settings::Record::Record() noexcept { body = pick(0); }

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  Settings::Record record;
  checks.fail_if("record-ordinary", bool(record.ordinary != 1));
  checks.fail_if("record-qualified", bool(record.qualified != 2));
  checks.fail_if("record-associated", bool(record.associated != 3));
  checks.fail_if("record-incomplete", bool(record.incomplete != 4));
  checks.fail_if("record-enclosing", bool(record.enclosing != 5));
  checks.fail_if("record-constant", bool(record.constant != 6));
  checks.fail_if("record-body", bool(record.body != 7));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
