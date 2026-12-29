// #3306 [class.conv.fct], [class.mfct].
// EXIT: 0

namespace example {
class Box {
  using Count = int;
  int value = 40;

public:
  operator int() const;
  explicit operator long() const;
};
}

example::Box::operator Count() const { return value + 2; }
inline example::Box::operator long() const { return value + 3; }

int main() {
  example::Box box;
  int implicit = box;
  return implicit != 42 || static_cast<long>(box) != 43;
}
