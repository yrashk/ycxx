// #3745: a member function template of a class template whose definition outside the class
// comes after the call has a return type that is still undeduced there
// ([dcl.spec.auto.general]/11).
template<class T> struct V { template<class U> auto get(U); };
int f() { V<int> v; return v.get(1); } //! error
template<class T> template<class U> auto V<T>::get(U u) { return u; }
int main() { return f() - 1; }
