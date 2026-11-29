template <class T>
struct S {
    int v;
    S(int) = delete;
    S(long x) : v(x) {}
    S() : S(T(1)) {} //! error
};

int main() { S<int> s; }
