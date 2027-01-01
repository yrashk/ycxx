// [dcl.init.aggr]. Use the final member expressions in declaration order.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

int arithmetic(int n)
{
    enum { Bias = 7 };
    Reading sample = {n * 3 - Bias, 0, (n + Bias) * 2};
    return observe(&sample);
}

int revised(int n)
{
    Reading sample = {evaluate(n + 2), evaluate(n + 1), n - 11};
    return observe(&sample);
}
}
