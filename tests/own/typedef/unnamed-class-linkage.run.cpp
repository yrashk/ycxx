// [dcl.typedef], [basic.link]: the first alias of the class type supplies the linkage name.
// A pointer alias does not supply it. A later alias names the same class and its same members.
// PEER: unnamed-class-linkage-peer.cpp
// CHECKS: peer-record-read peer-value-read
#include "../coverage-checks.h"
#include "unnamed-class-linkage.h"

int main() {
  ycxx_test::Checks<2> checks;
  records::Record record{{2}, records::AnotherName::ready};
  checks.fail_if("peer-record-read", records::read(&record) != 42);
  checks.fail_if("peer-value-read", records::read_value(record.payload) != 2);
  checks.report();
  return checks.passed() ? 0 : 1;
}
