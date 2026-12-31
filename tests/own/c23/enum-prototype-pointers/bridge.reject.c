// N3220 6.2.7 and 6.7.1. An intervening integer pointer does not merge distinct enum types.
// XFAIL: clang #3883 Clang retains the integer pointer and accepts the final declaration.
typedef enum { empty, filled } Capacity;
typedef enum { pending, done } Completion;
int probe(Capacity *);
int probe(unsigned int *);
int probe(Completion *); //! error:5
