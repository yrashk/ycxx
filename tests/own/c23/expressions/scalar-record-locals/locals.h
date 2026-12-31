#include "api.h"

void *relay(void *context, int input) {
    Token token;
    token.value = input;
    inspect(&token);
    return context;
}

unsigned int read_back(int input) {
    Token token;
    token.value = input;
    {
        struct Token token;
        token.value = 47;
        inspect(&token);
    }
    return token.value;
}
