// N3096 6.2.7 and 6.9.2. The first distinct enum conflicts at its declarator.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #5002 Clang selects int in a mixed composite.
enum E : int { e0 };
enum F : int { f0 };
extern enum F *link_fie;
extern int *link_fie;
enum E *link_fie; //! error:9
