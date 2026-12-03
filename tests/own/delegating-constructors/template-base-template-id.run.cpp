// [class.base.init]/2: a mem-initializer-id may be a simple-template-id naming a direct base,
// dependent in a template's definition and checked in each specialization. #1139.
template <class T>
struct Base {
    T v;
    Base(T x) : v(x) {}
};

template <class T>
struct D : Base<T> {
    D(T x) : Base<T>(x + 1) {}
};

struct E : Base<int> {
    E() : Base<int>{4} {}
};

int main() {
    D<int> d(1);
    E e;
    return d.v + e.v - 6;
}
