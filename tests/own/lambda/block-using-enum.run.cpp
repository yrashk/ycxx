// Generic lambda specializations see block-scope enumerators at their definition. [enum.udecl] (#1744)
// EXIT: 0
namespace palette {
enum class Shade { red = 7, amber = 4 };
enum class Alternate { red = 20 };
}

constexpr int add_shades(int delta) {
  using palette::Shade;
  using enum Shade;
  auto outer = [](auto value) { return static_cast<int>(red) + static_cast<int>(value); };
  {
    using palette::Alternate;
    using enum Alternate;
    auto inner = [](auto value) {
      return static_cast<int>(red) + static_cast<int>(amber) + static_cast<int>(value);
    };
    return outer(delta) + inner(delta);
  }
}

auto make_adder() {
  using palette::Shade;
  using enum Shade;
  return [](auto value) { return static_cast<int>(red) + static_cast<int>(value); };
}

static_assert(add_shades(1) == 33);
int main() {
  auto add = make_adder();
  return add(2) != 9 || add_shades(3) != 37;
}
