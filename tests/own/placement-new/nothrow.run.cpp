// CHECKS: from-pool-41 refused-null from-pool-0xa5 allocate-array-null from-pool-0
// CHECKS: nothrow-provider-status
#include "../coverage-checks.h"
// [expr.new]/20, [new.delete.single], [new.delete.array]: `new (std::nothrow) T` and
// `new (std::nothrow) T[n]` call the nothrow allocation functions, here replaced by an object the
// oracle compiled. A null result skips the initialization and is the expression's value.
// PEER: nothrow-provider.cpp
// EXIT: 0
using Size = decltype(sizeof(0));
namespace std {
struct nothrow_t {
  explicit nothrow_t() = default;
};
extern const nothrow_t nothrow;
}  // namespace std
void* operator new(Size, const std::nothrow_t&) noexcept;
void* operator new[](Size, const std::nothrow_t&) noexcept;

extern "C" void refuse_next_allocation();
extern "C" bool from_pool(const void*);
extern "C" int nothrow_provider_status(Size scalar, Size array);

static int evaluations;
static int counted(int v) noexcept {
  ++evaluations;
  return v;
}
template <class T> T* allocate_array(Size n) { return new (std::nothrow) T[n + 1](); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int* one = new (std::nothrow) int(counted(41));
  checks.fail_if("from-pool-41", (!from_pool(one) || *one != 41 || evaluations != 1) ? true : false);

  refuse_next_allocation();
  int* refused = new (std::nothrow) int(counted(7));
  checks.fail_if("refused-null", (refused != nullptr || evaluations != 1) ? true : false);

  Size n = 5;
  unsigned char* bytes = new (std::nothrow) unsigned char[n];
  checks.fail_if("from-pool-0xa5", (!from_pool(bytes) || bytes[4] != 0xa5) ? true : false);

  refuse_next_allocation();
  checks.fail_if("allocate-array-null", (allocate_array<long>(n) != nullptr) ? true : false);

  long* zeroed = allocate_array<long>(2);
  checks.fail_if("from-pool-0", (!from_pool(zeroed) || zeroed[0] != 0 || zeroed[1] != 0 || zeroed[2] != 0) ? true : false);

  // The refused requests count too: two ints, then 5 bytes, 6 longs and 3 longs.
  const int final_status = nothrow_provider_status(2 * sizeof(int), n + 6 * sizeof(long) + 3 * sizeof(long));
  checks.check("nothrow-provider-status", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
