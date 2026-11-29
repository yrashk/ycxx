// [class.base.init]/6: the injected-class-name of a class template names the constructor's
// class, so the mem-initializer delegates. #1139.
template <class T>
struct B {
    T a, b;
    constexpr B(T x, T y) : a(x), b(y) {}
    constexpr B(T x) : B(x, x) {}
};

template <class T>
struct S {
    int v;
    constexpr S(int x) : v(x) {}
    constexpr S() : S(1) {}
};

int main() {
    B<int> b(2);
    S<int> s;
    return b.a + b.b + s.v - 5;
}
