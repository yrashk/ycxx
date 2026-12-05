// The conditional's value operand does not require a definition of Constant::value.
// The reference passed to observe uses the defined object.
struct Constant {
  static const int value = 17;
};

struct Referenced {
  static const int value = 29;
};

const int Referenced::value;
const int alternative = 31;

const int* observed;
int evaluations;

const int& observe(const int& value) {
  observed = &value;
  return value;
}

int select(bool read_constant) {
  return read_constant ? (++evaluations, Constant::value) : observe(Referenced::value);
}

const int& select_reference(bool read_member) {
  return read_member ? Referenced::value : alternative;
}

int main() {
  if (select(true) != 17 || observed != nullptr || evaluations != 1)
    return 1;
  if (select(false) != 29 || observed != &Referenced::value || evaluations != 1)
    return 2;
  if (&select_reference(true) != &Referenced::value || &select_reference(false) != &alternative)
    return 3;
}
