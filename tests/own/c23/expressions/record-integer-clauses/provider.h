#include "api.h"

int arithmetic(int n)
{
    enum { Bias = 7 };
    struct Reading sample = {n * 3 - Bias, .code = (n + Bias) * 2};
    return observe(&sample);
}

int revised(int n)
{
    struct Reading sample = {
        evaluate(n),
        evaluate(n + 1),
        .low = evaluate(n + 2),
        .code = n - 11
    };
    return observe(&sample);
}
