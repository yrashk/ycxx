template <class T>
struct Base {
    T v;
    Base(T x) : v(x) {}
};

template <class T>
struct D : Base<T> {
    D(T x) : Base<long>(x) {} //! error
};

int main() { D<int> d(1); }
