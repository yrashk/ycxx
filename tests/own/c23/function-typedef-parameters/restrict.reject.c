// N3096 6.7.3. The typedef names a function, so this pointer cannot be restrict-qualified.
typedef int Fn(int);
int transform(Fn *restrict f, int x);
//! error[ycxx]@3:19
//! error[gcc]@3:1
//! error[clang]@3:18
