// N3220 6.7.4.1 and 6.7.7.2. The enum comes first and has a signed compatible integer.
// FLAGS: -fcompat=clang -pedantic-errors
// XFAIL: gcc #4852 GCC accepts the two equally qualified pointees.
typedef enum { cold = -1, warm = 1 } Temperature;
int read_sample(volatile Temperature *);
int read_sample(volatile int *); //! error:5
