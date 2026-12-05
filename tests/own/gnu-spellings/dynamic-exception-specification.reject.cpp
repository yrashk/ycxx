// #2117: only the empty `throw ()` is accepted; a dynamic exception specification that lists
// types is ill-formed since C++17 ([diff.cpp17.except]), as in GCC 16.2 and Clang 23.1.5.
void f() throw (int); //! error
