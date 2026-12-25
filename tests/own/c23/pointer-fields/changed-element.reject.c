// N3096 6.7.2.3p1 and 6.7.6.1p2. The element pointers have different referenced types.
struct List { int *items[2]; };
struct List { long *items[2]; }; //! error:8
