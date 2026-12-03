// [dcl.fct.def.delete]/1, [temp.friend]/1: a deleted friend function template defined in a class
// template is a hidden friend; a program that does not select it is well-formed.
template <int V>
struct K {
    template <class L, class R>
    friend constexpr auto operator,(L, R) noexcept = delete;
    static constexpr int value = V;
};

struct M {
    template <class R>
    friend bool operator==(M, R) = delete;
    int v = 0;
};

int main() { return K<0>::value + M{}.v; }
