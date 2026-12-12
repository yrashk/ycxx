// #2989: [dcl.init.general], [temp.variadic]: expand each complete braced initializer-clause.
template<int I> struct Leaf { int value; };
template<int... Is> struct Product : Leaf<Is>... {};

template<int... Is>
constexpr Product<Is...> make() {
    return {{Is}...};
}

template<int... Is>
struct Env : Product<Is...> {
    constexpr Env() : Product<Is...>{{Is}...} {}
};

struct Box { int value; };

template<int... Is>
constexpr int array_values() {
    Box boxes[]{{1}, {Is}..., {41}};
    return boxes[0].value + boxes[sizeof...(Is) + 1].value;
}

constexpr Product<> empty = make<>();
static_assert(static_cast<Leaf<42>>(make<1, 42>()).value == 42);
static_assert(static_cast<Leaf<42>>(Env<1, 42>()).value == 42);
static_assert(array_values<>() == 42);
static_assert(array_values<9, 10>() == 42);

template<class... T>
int ordered(T... values) {
    Box boxes[]{{values}...};
    return 10 * boxes[0].value + boxes[1].value;
}

int main() {
    return ordered(4, 2) == 42 && static_cast<Leaf<42>>(make<1, 42>()).value == 42 &&
                   static_cast<Leaf<42>>(Env<1, 42>()).value == 42
               ? 0 : 1;
}
