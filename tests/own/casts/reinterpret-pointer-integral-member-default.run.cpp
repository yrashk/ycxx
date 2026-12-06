// CHECKS: reader-read-30 reader-read-21
#include "../coverage-checks.h"
// #199, [expr.reinterpret.cast], [dcl.fct.default]: the comma inside the cast's
// template arguments belongs to the first default. The second default remains usable.
// EXIT: 0
template<class T, class U>
struct Pair {
  T first;
  U second;
};

Pair<int, long> item = {23, 41};

unsigned long item_bits() {
  return reinterpret_cast<unsigned long>(&item);
}

struct Reader {
  int read(Pair<int, long>* p = reinterpret_cast<Pair<int, long>*>(item_bits()),
           int extra = 7) {
    return p->first + extra;
  }
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Reader reader;
  Pair<int, long> other = {14, 52};
  checks.fail_if("reader-read-30", (reader.read() != 30) ? true : false);
  checks.fail_if("reader-read-21", (reader.read(&other) != 21) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
