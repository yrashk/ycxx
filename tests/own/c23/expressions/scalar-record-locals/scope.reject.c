// N3096 6.2.1. The inner token has gone out of scope before the return.
#include "api.h"
unsigned int bad(int input) {
    {
        Token token;
        token.value = input;
    }
    return token.value; //! error:12
}
