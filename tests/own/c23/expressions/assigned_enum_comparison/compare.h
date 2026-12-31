#include "api.h"

int success(int x) {
    int ok;
    ok = (run(x) == Good);
    return ok;
}

int failure(int x) {
    int failed;
    failed = (run(x) != Good);
    return failed;
}
