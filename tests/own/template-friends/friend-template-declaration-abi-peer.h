// The class friend-template-declaration-abi.run.cpp and its Clang peer share (#1765): it befriends
// function templates with type-constraints, which only the peer defines.
template <class T>
concept Small = sizeof(T) <= 4;

template <class T>
class M {
    T x = 3;

public:
    template <Small U>
    friend int get(const M<U>&);
    template <Small... Us>
    friend int sum(const M<Us>&...);
};
