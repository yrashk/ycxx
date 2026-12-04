// #1191 [dcl.array]/1, [temp.alias]/2: an alias template specialization whose value-dependent
// bound is zero or negative is ill-formed. The error is at the bound, as the alias's type-id is
// formed with the arguments of `zero`, `negative` and `none`; `shifted<3>` is fine.
template <int M> using shifted = int[M - 2]; //! error
template <class T> using emptied = char[sizeof(T) - sizeof(T)]; //! error

shifted<3> fine;
shifted<2> zero;
shifted<1> negative;
emptied<int> none;

int main() {}
