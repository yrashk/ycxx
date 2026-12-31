#include "api.h"

void dispatch(int code) {
    send((Action)code);
}

int request(int code) {
    Decision result;
    result = decide((Action)code);
    return result;
}
