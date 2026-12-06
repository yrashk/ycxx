// CHECKS: inspect-ordinary tagged-probe-status
#include "../../coverage-checks.h"
// [basic.stc.dynamic], [new.delete.single], [expr.new], [expr.delete]
// PEER: tagged-scalar-provider.cpp
using Count = decltype(sizeof(0));
namespace std { enum class align_val_t : Count {}; }
namespace fixture { struct Token { int key; }; }
using Tag = fixture::Token;
using Alignment = std::align_val_t;

extern "C++" {
  void* operator new(Count, const Tag&) noexcept;
  void* operator new(Count, Alignment, const Tag&) noexcept;
  void operator delete(void*, const Tag&);
  void operator delete(void*, Alignment, const Tag&) noexcept;
}

extern "C" int inspect_ordinary(int*);
extern "C" int tagged_probe_status();

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  Tag first{13};
  void* storage = ::operator new(17, first);
  ::operator delete(storage, first);

  Alignment alignment = static_cast<Alignment>(alignof(unsigned long));
  Tag second{29};
  void* aligned = ::operator new(23, alignment, second);
  ::operator delete(aligned, alignment, second);

  int* ordinary = new int(73);
  checks.fail_if("inspect-ordinary", (inspect_ordinary(ordinary) != 73) ? true : false);
  delete ordinary;
  const int final_status = tagged_probe_status();
  checks.check("tagged-probe-status", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
