// [dcl.link] and [dcl.fct]. The adjusted callback signatures differ.
typedef int Fn(int);
extern "C" int apply(Fn, int);
extern "C" int apply(int (*)(unsigned int), int);
//! error@4:16
