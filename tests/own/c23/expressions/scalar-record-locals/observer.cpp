extern "C" {
#include "api.h"
}

static int calls;
static int last;

extern "C" void inspect(Token *token) {
    ++calls;
    last = token->value;
    token->value = 83;
}

int main() {
    Token caller{11};
    if (relay(&caller, 29) != &caller || calls != 1 || last != 29) return 1;
    if (relay(nullptr, -13) != nullptr || calls != 2 || last != -13) return 2;
    if (read_back(-7) != 0u - 7u || calls != 3 || last != 47) return 3;
    if (read_back(53) != 53 || calls != 4 || last != 47) return 4;
    return caller.value != 11;
}
