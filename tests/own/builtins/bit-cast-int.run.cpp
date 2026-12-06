// CHECKS: calls once external-from-signed external-from-unsigned
#include "../coverage-checks.h"
template<class To, class From>
constexpr To cast_ref(const From& source) {
  return __builtin_bit_cast(To, source);
}

static_assert(sizeof(int) == 4 && sizeof(unsigned int) == sizeof(int));
static_assert(__is_same(decltype(__builtin_bit_cast(unsigned int, 17)), unsigned int));
static_assert(__is_same(decltype(__builtin_bit_cast(int, 17u)), int));
static_assert(cast_ref<unsigned int>(17) == 17u);
static_assert(cast_ref<unsigned int>(-1) == 0xffffffffu);
static_assert(cast_ref<unsigned int>(-2147483647 - 1) == 0x80000000u);
static_assert(cast_ref<int>(0xffffffffu) == -1);
static_assert(cast_ref<int>(0x80000000u) == -2147483647 - 1);
static_assert(cast_ref<int>(-42) == -42);

constexpr int source_once(int value, int& calls) {
  ++calls;
  return value;
}

constexpr bool once(int value) {
  int calls = 0;
  const unsigned int bits = cast_ref<unsigned int>(source_once(value, calls));
  return calls == 1 && cast_ref<int>(bits) == value;
}
static_assert(once(-7));

unsigned int external_from_signed(const int& source) { return cast_ref<unsigned int>(source); }
int external_from_unsigned(const unsigned int& source) { return cast_ref<int>(source); }

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks, int argc, char**) {
  const int negative = -argc;
  const unsigned int all_ones = 0xffffffffu;
  int calls = 0;
  (void)__builtin_bit_cast(unsigned int, source_once(negative, calls));
  checks.fail_if("calls", bool(calls != 1));
  checks.fail_if("once", bool(!once(negative)));
  checks.fail_if("external-from-signed", bool(external_from_signed(negative) != static_cast<unsigned int>(negative)));
  checks.fail_if("external-from-unsigned", bool(external_from_unsigned(all_ones) != -1));
  return 0;
}

int main(int argc, char** argument_values) {
  Coverage checks;
  const int status = exercise(checks, argc, argument_values);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
