// CHECKS: equivalent-parameter-object distinct-parameter-object parameter-object-value
// CHECKS: distinct-parameter-object-value
#include "../../coverage-checks.h"
// #317: equivalent arguments name one parameter object across templates
// ([temp.param], [temp.arg.nontype]). Its address differs from the source's.
// EXIT: 0
struct Key {
  long value;
  bool active;
};

constexpr Key stored{9};

template<Key Value>
const Key* address() {
  return &Value;
}

template<Key Value>
const Key* other_address() {
  return &Value;
}

using Coverage = ycxx_test::Checks<4>;

int exercise(Coverage& checks) {
  const Key* named = address<stored>();
  const Key* explicit_zero = other_address<Key{9, false}>();
  const Key* implicit_zero = address<Key{9}>();
  const Key* different = address<Key{9, true}>();

  if (checks.fail_if("equivalent-parameter-object", named == &stored || named != explicit_zero || named != implicit_zero))
    return 1;
  if (checks.fail_if("distinct-parameter-object", named == different))
    return 2;
  if (checks.fail_if("parameter-object-value", named->value != 9 || named->active))
    return 3;
  const int final_status = different->value == 9 && different->active ? 0 : 4;
  checks.check("distinct-parameter-object-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
