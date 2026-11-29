// Delegating definitions outside the class: of a class template's constructor, of a member
// constructor template, of a nested class of a class template, and of a constructor template of
// an ordinary class with a dependent argument. #1139.
template <class T>
struct S {
    T v;
    S(T x);
    S();
    template <class It>
    S(It a, It b);
    struct N {
        int w;
        N(int x) : w(x) {}
        N() : N(9) {}
    };
};
template <class T>
S<T>::S(T x) : v(x) {}
template <class T>
S<T>::S() : S(T(7)) {}
template <class T>
template <class It>
S<T>::S(It a, It b) : S(T(*a + *b)) {}

struct L {
    int v;
    L(int x, int y) : v(x + y) {}
    template <class T>
    L(T* p);
};
template <class T>
L::L(T* p) : L(*p, 1) {}

int main() {
    S<int> a;
    int arr[2] = {1, 2};
    S<int> b(arr, arr + 1);
    S<int>::N n;
    int i = 2;
    L l(&i);
    return a.v == 7 && b.v == 3 && n.w == 9 && l.v == 3 ? 0 : 1;
}
