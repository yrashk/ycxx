// N3096 6.2.7 and 6.9.2. The first distinct enum conflicts at its declarator.
// FLAGS: -fcompat=spec -pedantic-errors
// XFAIL: clang #5002 Clang selects int in a mixed composite.
enum E : int { e0 };
enum F : int { f0 };
extern int *link_ife;
extern enum F *link_ife;
enum E *link_ife; //! error:9
