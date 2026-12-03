// [class.base.init]/6: a constructor that delegates to itself is ill-formed; the specialization's
// target is known only in the instantiation. #1139.
template <class T>
struct C {
    C(T) : C(T()) {} //! error
};

int main() { C<int> c(1); }
