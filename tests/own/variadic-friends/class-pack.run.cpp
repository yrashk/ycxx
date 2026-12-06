// CHECKS: before reader-read
#include "../coverage-checks.h"
// [class.friend]/3, [temp.variadic]. Each expanded type gets private access.
// XFAIL: ycxx does not support variadic friend declarations (#259).
struct Reader;
struct Writer;

template<class... Friends>
class Vault {
  friend Friends...;
  int value = 20;
};

using SharedVault = Vault<Reader, Writer>;
struct Reader {
  static int read(const SharedVault& vault) { return vault.value; }
};
struct Writer {
  static void increment(SharedVault& vault) { ++vault.value; }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  SharedVault vault;
  const int before = Reader::read(vault);
  Writer::increment(vault);
  checks.fail_if("before", bool(before != 20));
  checks.fail_if("reader-read", bool(Reader::read(vault) != 21));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
