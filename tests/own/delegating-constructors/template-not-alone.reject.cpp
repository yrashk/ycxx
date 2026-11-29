template <class T>
struct S {
    int v;
    S(int x) : v(x) {}
    S() : S(1), v(2) {} //! error
};

int main() { S<int> s; }
