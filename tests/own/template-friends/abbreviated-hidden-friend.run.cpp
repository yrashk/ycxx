// [dcl.fct] and [temp.friend]: placeholder parameters in friend definitions invent a template head.
template<class T, class U> concept Same = __is_same(T, U);

template<class T> struct Mask {
  T value;

  friend constexpr Mask choose(const Mask& k, Same<bool> auto a, Same<bool> auto b) {
    return {static_cast<T>(k.value ? a : b)};
  }

  template<class Tag>
  friend constexpr Mask choose_tag(const Mask& k, Tag*, Same<bool> auto a, Same<bool> auto b) {
    return choose(k, a, b);
  }
};

template<class M, class T> concept Selectable = requires(M mask, T argument) { choose(mask, argument, false); };
static_assert(Selectable<Mask<int>, bool> && !Selectable<Mask<int>, int>);
static_assert(choose(Mask<int>{1}, true, false).value == 1);
static_assert(choose(Mask<long>{0}, true, false).value == 0);
static_assert(choose_tag(Mask<long>{1}, static_cast<void*>(nullptr), true, false).value == 1);

int main() {
  volatile bool selected = true;
  return choose(Mask<int>{1}, selected, false).value != 1;
}
