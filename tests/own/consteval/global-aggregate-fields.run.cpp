// CHECKS: stored-context automatic-byte automatic-context automatic-enabled automatic-checksum
#include "../coverage-checks.h"
constexpr int evaluation_context() noexcept {
  if consteval {
    return 23;
  } else {
    return 47;
  }
}

struct Record {
  unsigned char byte;
  int context;
  bool enabled;
  unsigned long long checksum;
};

constexpr Record stored{7, evaluation_context(), true, 0x123456789abcULL};

static_assert(stored.byte == 7);
static_assert(stored.context == 23);
static_assert(stored.enabled);
static_assert(stored.checksum == 0x123456789abcULL);

constexpr unsigned long long read_from_function() {
  return stored.byte + stored.context + stored.enabled + stored.checksum;
}

static_assert(read_from_function() == 0x123456789abcULL + 31);


constexpr int read_from_pointer(const Record* record) {
  return record->context;
}

constexpr bool distinct_field_addresses(const Record* record) {
  return static_cast<const void*>(&record->byte) !=
         static_cast<const void*>(&record->checksum);
}

static_assert(read_from_pointer(&stored) == 23);
static_assert(distinct_field_addresses(&stored));

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Record automatic{3, evaluation_context(), false, 41};
  checks.fail_if("stored-context", bool(stored.context != 23));
  checks.fail_if("automatic-byte", bool(automatic.byte != 3));
  checks.fail_if("automatic-context", bool(automatic.context != 47));
  checks.fail_if("automatic-enabled", bool(automatic.enabled));
  checks.fail_if("automatic-checksum", bool(automatic.checksum != 41));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
