// N3220 4p6, 6.7.7.1p6, 6.7.7.4p14 and 6.10.5. A macro supplies the result alias.
typedef struct { int whole; int remainder; } Division;
#define RESULT Division
extern RESULT (divide_pair)(int, int) __attribute__((__nothrow__));
Division divide_pair(int lhs, int rhs);
