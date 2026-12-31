#include "api.h"

Operation keep(Operation fn) {
    return fn;
}

Operation pick(void) {
    return advance;
}

Operation zero_result(void) {
    return 0;
}

Operation null_result(void) {
    return nullptr;
}
