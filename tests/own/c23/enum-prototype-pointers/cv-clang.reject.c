// N3220 6.7.4.1 and 6.7.7.2. Both qualifiers belong to the pointee.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4852 GCC accepts the two equally qualified pointees.
typedef enum { first, second } Stage;
int inspect(const volatile Stage *);
int inspect(const volatile unsigned int *); //! error:5
