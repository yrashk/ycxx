// CHECKS: read-tag-17 read-tag-29 peer
#include "../coverage-checks.h"
// #209 Itanium C++ ABI §5.1.6. The peer calls specializations defined in this object.
// PEER: dependent-consteval-call-peer.cpp
// EXIT: 0
template<int Code>
struct Tag { int payload; };

template<class T>
consteval int code_for() { return sizeof(T); }

template<class T>
using TagFor = Tag<code_for<T>()>;

template<class T>
int read_tag(const TagFor<T>& tag) { return tag.payload; }

int peer();

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  Tag<2> short_tag{17};
  Tag<5> long_tag{29};
  checks.fail_if("read-tag-17", (read_tag<char[2]>(short_tag) != 17) ? true : false);
  checks.fail_if("read-tag-29", (read_tag<char[5]>(long_tag) != 29) ? true : false);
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
