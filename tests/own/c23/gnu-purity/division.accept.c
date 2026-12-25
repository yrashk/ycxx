// N3096 7.24.6.2 and N3220 4p6, 6.7.7.4p14. GNU const applies to the function.
typedef struct { int quotient; int residue; } Division;
typedef Division Answer;
extern Division divide_pair(int, int) __attribute__((__nothrow__)) __attribute__((__const__));
extern Answer divide_pair(int numerator, int denominator);
