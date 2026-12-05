// An explicit call to a generic lambda can use a value-dependent template default.
// [temp.arg.explicit], [temp.deduct.general].
struct Value {
  static constexpr int member = 5;
};

int main() {
  auto from_member = []<class T, int N = T::member> { return N; };
  if (from_member.operator()<Value>() != 5) return 1;
  if (from_member.operator()<Value, 7>() != 7) return 2;

  auto from_size = []<class T, int N = sizeof(T)> { return N; };
  if (from_size.template operator()<char>() != 1) return 3;
  if (from_size.template operator()<char, 9>() != 9) return 4;
}
