// N3096 6.2.7 and 6.7.6.3. The nested parameter changes signedness.
typedef int Fn(int);
int apply(Fn, int);
int apply(int (*)(unsigned int), int);
//! error@4:5
