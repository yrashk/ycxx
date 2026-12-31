#include "api.h"

int batch(int n)
{
    struct Batch result = {
        11, {n - 1, [2] = triple(n + 2), -n}, 17
    };
    return inspect_batch(&result);
}

int frame(int n)
{
    struct Frame result = {{n, [3] = n + 1}, 23};
    return inspect_frame(&result);
}
