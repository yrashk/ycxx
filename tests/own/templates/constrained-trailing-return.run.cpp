// [dcl.type.auto.deduct]: constrain the replacement type in value and reference returns.
namespace constraints {
template<class T> concept Result = __is_same(T, int);
template<class T, class U> concept Same = __is_same(T, U);
}

template<class T> constexpr auto value(T input) -> constraints::Result auto { return input; }
template<class T> constexpr auto ref(T& input) -> ::constraints::Same<T> auto& { return input; }

int main() {
  volatile int input = 41;
  int result = value(input);
  ++ref(result);
  return result == 42 ? 0 : 1;
}
