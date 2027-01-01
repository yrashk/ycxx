// N3096 6.2.7 and 6.9.2. The first distinct enum conflicts at its declarator.
enum E : int { e0 };
enum F : int { f0 };
extern enum F *link_fei;
extern enum E *link_fei; //! error:16
int *link_fei;
