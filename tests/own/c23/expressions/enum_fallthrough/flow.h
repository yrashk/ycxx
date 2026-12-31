#include "api.h"

int start(int value) {
    if (check(value, Open) != Ready) {
        cleanup(value);
    }
    return finish(value);
}

int drain(int value) {
    while (check(value, Poll) == Ready) {
        value = value - 1;
    }
    return finish(value);
}
