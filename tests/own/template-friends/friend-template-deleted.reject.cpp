// [dcl.fct.def.delete]/2: a program that selects a deleted friend function template, which
// argument-dependent lookup finds, is ill-formed.
template <int V>
struct K {
    template <class R>
    friend bool operator==(K, R) = delete;
};

struct M {
    template <class R>
    friend bool operator==(M, R) = delete;
};

int main() {
    K<0> a;
    M m;
    return (a == 1) + //! error
           (m == 1);  //! error
}
