// #2394: ill-formed explicit instantiations of functions ([temp.explicit]). One takes no storage
// class but thread_local and no inline, constexpr or consteval specifier (/3), does not define
// its function (/2's grammar), names a specialization of a template (/1), and names a declared
// member (/4).
template <class C> int get(C c) { return int(c); }
template <class T> struct S { int f(); };
template <class T> int S<T>::f() { return 0; }
struct P { int f(); };

extern template static int get<char>(char); //! error
extern template inline int get<short>(short); //! error
template constexpr int get<int>(int); //! error
template int get<long>(long) { return 1; } //! error
extern template int S<int>::g(); //! error
extern template int P::f(); //! error
template int get<int>(int, int); //! error

int main() { return 0; }
