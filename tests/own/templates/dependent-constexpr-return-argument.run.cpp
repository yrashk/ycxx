// #3298 [temp.dep.constexpr], [temp.arg.nontype], [module.global.frag]/4.
// EXIT: 0

template<class T, int N>
struct Result {
  T value;
};

constexpr int next(int value) { return value + 1; }

template<class T, int N>
Result<T, next(N)> make(T value) { return {value}; }

static_assert(__is_same(decltype(make<int, 2>(42)), Result<int, 3>));

int main() {
  return make<int, 2>(42).value != 42;
}
