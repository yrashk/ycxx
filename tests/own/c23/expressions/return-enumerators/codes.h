#include "api.h"

unsigned long mismatch(void) {
    Result result = Lost;
    return result != Won;
}

unsigned int unsigned_code(int ok) {
    return ok ? Won : Lost;
}

unsigned char byte_code(int ok) {
    return ok ? Won : Lost;
}

long signed_code(int ok) {
    return ok ? Won : Lost;
}

long hidden(int Won) {
    return Won;
}
