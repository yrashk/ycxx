// N3096 6.7.6. The pointer declarator needs its closing parenthesis.
int (*pick(void)(int);
//! error[gcc]@2:22
//! error[clang]@2:22
//! error[clang]@2:11
//! error[ycxx]@2:17
