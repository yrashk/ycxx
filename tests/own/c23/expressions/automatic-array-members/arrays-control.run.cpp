// [dcl.init.aggr] and [conv.integral]. Make conversions and skipped elements explicit.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

int batch(int n)
{
    Batch result = {11, {n - 1, 0, triple(n + 2), -n}, 17};
    return inspect_batch(&result);
}

int frame(int n)
{
    Frame result = {{static_cast<unsigned char>(n), 0, 0, static_cast<unsigned char>(n + 1)}, 23};
    return inspect_frame(&result);
}
}
