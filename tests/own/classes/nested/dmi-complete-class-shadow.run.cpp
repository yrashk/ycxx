// A nested class's default member initializer finds a later member of its enclosing class
// before a namespace-scope name ([class.mem.general]/8, [basic.lookup.unqual]), through value,
// aggregate and designated initialization.
// EXIT: 0

constexpr int later = 1;

struct Outer {
  struct Nested {
    int v = later;
    int w = 0;
  };
  static constexpr int later = 6;
};

static_assert(Outer::Nested().v == 6);
static_assert(Outer::Nested{}.v == 6);
static_assert(Outer::Nested{.w = 2}.v == 6);

int main() {
  Outer::Nested value = Outer::Nested();
  Outer::Nested braced{};
  if (value.v != 6 || braced.v != 6) return 1;
  return 0;
}
