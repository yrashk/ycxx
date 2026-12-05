struct Factor { int value; };

int product;

void operator*(Factor factor, int input) { product = factor.value * input; }

struct Values {
  using Type = int;
  static constexpr Factor x{7};
};

template<class T>
int multiply(int i) {
  typename T::Type* retained = &i;
  {
    T::x * i;
  }
  return *retained;
}

int main() {
  const int input = multiply<Values>(3);
  return input != 3 || product != 21;
}
