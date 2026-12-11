int& return_static() {
  static int value;
  return value;
}

int& return_lvalue_reference(int& value) { return value; }
int&& return_rvalue_reference(int&& value) { return value; }

decltype(auto) deduce_value(int value) { return value; }
decltype(auto) deduce_rvalue_reference(int&& value) { return (value); }
static_assert(__is_same(decltype(deduce_value(0)), int));
static_assert(__is_same(decltype(deduce_rvalue_reference(0)), int&&));

struct Source {
  operator int() & = delete;
  operator int() && { return 1; }
};

int convert_eligible_class() {
  Source source;
  return source;
}

int& reject_parameter(int value) {
  return value;  //! error
}

int& reject_local() {
  int value = 0;
  return (value);  //! error
}
