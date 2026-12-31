#include "api.h"

unsigned long size_result(int code) {
    Result r;
    r = obtain(code);
    return r;
}

unsigned char small_result(int code) {
    Status r;
    r = obtain(code);
    return r;
}

void *pointer_result(int code, void *context) {
    Result r;
    r = obtain(code);
    if (r < 0) return 0;
    return context;
}
