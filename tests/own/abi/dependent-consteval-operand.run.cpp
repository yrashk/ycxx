// CHECKS: read-slot peer
#include "../coverage-checks.h"
// #209 Itanium C++ ABI §5.1.6. The peer calls the specialization defined in this object.
// PEER: dependent-consteval-operand-peer.cpp
// EXIT: 0
consteval int slot(int key, int padding) { return key + padding; }

template<int Index>
struct Tag { int payload; };

template<int Key>
using Selected = Tag<slot(Key, 3)>;

template<int Key>
int read_slot(const Selected<Key>& item) { return item.payload; }

int peer();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Tag<5> item{19};
  checks.fail_if("read-slot", (read_slot<2>(item) != 19) ? true : false);
  const int final_status = peer();
  checks.check("peer", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
