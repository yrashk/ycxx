// [temp.dep.expr], [temp.variadic]: the lambda's explicit template arguments
// are still unbound when instantiated via its enclosing member function.
template<unsigned... I> struct Indices {};

template<class T> struct Receiver {
  template<unsigned I> constexpr auto get() const { return I + 42; }
};

struct Attributes {
  template<class T, class... Args>
  static constexpr T pick(T first, Args... rest) { return (first + ... + rest); }
};

template<class T, class Key, class Positions>
struct Sender : Receiver<T> {
  constexpr decltype(auto) attributes() const {
    return [this]<unsigned... I>(Indices<I...>) -> decltype(auto) {
      return Key::pick(this->template get<0>(), this->template get<I + 1>()...);
    }(Positions{});
  }
};

int main() {
  if (Sender<int, Attributes, Indices<>>{}.attributes() != 42) return 1;
  if (Sender<int, Attributes, Indices<1, 3>>{}.attributes() != 132) return 2;
}
