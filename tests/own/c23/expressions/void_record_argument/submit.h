#include "api.h"

int submit(int code) {
    struct Ticket local;
    local.code = code;
    local.guard = 43;
    stamp(&local);
    if (inspect(&local, code, 43)) return 1;
    return local.code;
}
