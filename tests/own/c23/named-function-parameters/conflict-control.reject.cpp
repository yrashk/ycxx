// [dcl.link] and [dcl.fct]. The adjusted callback results differ.
extern "C" int apply(int f(int), int);
extern "C" int apply(void (*)(int), int);
//! error@3:16
