// Default member initializers of a nested class are complete-class contexts of every enclosing
// class ([class.mem.general]/8), including when the nested class is used as a by-value field.
// EXIT: 0

struct Outer {
  struct Nested {
    int a = later;
    int b = later + 1;
  };
  Nested n;
  static constexpr int later = 99;
};

static_assert(Outer::Nested{}.a == 99 && Outer::Nested{}.b == 100);

int main() {
  Outer::Nested n{};
  if (n.a != 99 || n.b != 100) return 1;
  return 0;
}
