// N3096 6.2.7. The second declaration changes the callback signature.
typedef int (*Hook)(int);
extern Hook table[2];
int (*table[2])(int, int);
//! error@4:7
