// N3096 6.2.7 and 6.9.2. The first distinct enum conflicts at its declarator.
// FLAGS: -fcompat=gcc -pedantic-errors
// XFAIL: clang #5002 Clang selects int in a mixed composite.
enum E : int { e0 };
enum F : int { f0 };
extern enum E *link_eif;
extern int *link_eif;
enum F *link_eif; //! error:9
