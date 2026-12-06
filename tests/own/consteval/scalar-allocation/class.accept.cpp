// [expr.const.core]: allocation can construct and destroy an object of class type.
struct Value {
  int number;
  constexpr Value(int n) : number(n) {}
};

constexpr int read() {
  Value* data = new Value(42);
  int value = data->number;
  delete data;
  return value;
}

static_assert(read() == 42);
