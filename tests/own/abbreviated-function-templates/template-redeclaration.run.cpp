// An abbreviated function template is the template whose head has its invented parameters
// ([dcl.fct]/22): `int written(auto)` defines `template <class T> int written(T)`, as the
// draft's example redeclares `g1`. GCC 16 declares a second template, and the call is ambiguous
// (docs/compatibility.toml, abbreviated-template-redeclaration).
// XFAIL: gcc call of overloaded 'written(int)' is ambiguous
template <class T> int written(T);
int written(auto x) { return x + 100; }
template <class T> concept Small = sizeof(T) <= 4;
template <Small T> int constrained(T);
int constrained(Small auto x) { return x + 1; }
int main() { return written(1) == 101 && constrained(1) == 2 ? 0 : 1; }
// EXIT: 0
