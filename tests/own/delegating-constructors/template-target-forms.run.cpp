// Delegation in a class template: a target named by the template-id `P<T>`, a braced
// initializer, a pack expansion among the arguments and a constructor template as the target
// ([class.base.init]/1, /6, [temp.local]/1, [temp.variadic]). #1139.
template <class... Ts>
struct tag {};

template <class T>
struct P {
    T a, b;
    int n;
    template <class... U>
    P(tag<U...>, T x, T y) : a(x), b(y), n(sizeof...(U)) {}
    P(T x) : P<T>(tag<int, int>{}, x, x + 1) {}
    P() : P{tag<>{}, T(5), T(6)} {}
    template <class... U>
    P(int, U... u) : P(tag<U...>{}, u...) {}
};

int main() {
    P<int> p(3);
    if (p.a != 3 || p.b != 4 || p.n != 2) return 1;
    P<long> q;
    if (q.a != 5 || q.b != 6 || q.n != 0) return 2;
    P<int> r(0, 7, 8);
    if (r.a != 7 || r.b != 8 || r.n != 2) return 3;
    return 0;
}
