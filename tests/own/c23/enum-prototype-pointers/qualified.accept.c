// N3220 6.7.4.1 and 6.7.7.2. Equal qualification at the pointee must be preserved.
// XFAIL: clang #3883 Clang rejects matched qualified enum and integer pointer formals.
typedef enum { normal, urgent } Priority;
int read_priority(const Priority *);
int read_priority(const unsigned int *);
int poll(volatile unsigned int *);
int poll(volatile Priority *);
int watch(const volatile Priority *);
int watch(const volatile unsigned int *);
