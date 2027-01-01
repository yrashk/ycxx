// N3096 6.2.7. A typedef cannot hide a mismatched parameter list.
typedef int (*Operation)(int);
extern Operation callback;
int (*callback)(int, int);
//! error@4:7
