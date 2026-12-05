// [dcl.ambig.res], [expr.mul] (#1881).
// EXIT: 0
struct Record {
  unsigned value;
  Record(unsigned number, unsigned offset = 0) : value(number + offset) {}
};

Record named_parameter(unsigned(value));
Record pointer_parameter(unsigned(*value));
static_assert(__is_same(decltype(named_parameter), Record(unsigned)));
static_assert(__is_same(decltype(pointer_parameter), Record(unsigned*)));

int main() {
  int n = 3;
  Record first(unsigned(n) * 20);
  Record nested(unsigned((n)) * 20);
  Record pair(unsigned(n) * 20, 1);
  return first.value != 60 || nested.value != 60 || pair.value != 61;
}
