// N3220 6.7.4.1 and 6.7.7.2. Clang rejects the matching const mixed pair.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4852 GCC accepts the two equally qualified pointees.
typedef enum { none, partial, full } Capacity;
typedef const Capacity Input;
int measure(const unsigned int *);
int measure(Input *); //! error:5
