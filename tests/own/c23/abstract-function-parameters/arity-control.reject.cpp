// [dcl.link] and [dcl.fct]. These declarations cannot overload.
extern "C" int apply(int (int), int);
extern "C" int apply(int (*)(void), int);
//! error@3:16
