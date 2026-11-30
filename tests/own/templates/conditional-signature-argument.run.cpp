// [temp.arg.nontype], [expr.cond], [temp.over.link]: a function template whose signature has a
// value-dependent conditional template argument; each specialization is its own function, mangled
// `X qu <condition> <then> <else> E` (Itanium C++ ABI §5.1.6), as GCC writes it (#1781).
// EXIT: 0
template <class T> concept Four = sizeof(T) == 4;
template <class T, int k> struct S { int v = k; };
template <class T> S<T, Four<T> ? 1 : 2> pick(T) { return {}; }
int main() { return pick(1).v == 1 && pick('c').v == 2 ? 0 : 1; }
