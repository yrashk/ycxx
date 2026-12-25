// N3096 7.24.6.2 and N3220 4p6, 6.7.7.4p14. The GNU suffixes preserve the record result.
typedef struct { int quotient; int remainder; } Division;
typedef Division Answer;
#define CHECK_RESULT __attribute__((__warn_unused_result__))
extern Division divide_pair(int, int)
    __attribute__((__nothrow__, __const__)) CHECK_RESULT;
extern Answer divide_pair(int numerator, int denominator);
