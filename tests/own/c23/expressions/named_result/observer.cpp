extern "C" {
#include "api.h"
}

struct Seal { int mark; };

int main() {
    Frame first{11, 23};
    Frame second{11, 23};
    const Frame fixed{31, 37};
    Seal seal{41};
    Item *slot = &first;
    const Item *view = &fixed;
    Token *token = &seal;

    if (identity(&second) != &second || as_const(slot) != &first) return 1;
    Frame *selected = current(&slot);
    if (selected != &first || slot != &first) return 2;
    selected->payload = 53;
    if (first.payload != 53 || second.payload != 23) return 3;
    slot = &second;
    if (current(&slot) != &second || observe(&view) != &fixed) return 4;
    if (pass_token(token) != &seal || read_token(&token) != &seal) return 5;

    slot = nullptr;
    view = nullptr;
    token = nullptr;
    if (current(&slot) || observe(&view) || read_token(&token)) return 6;
    if (identity(nullptr) || as_const(nullptr) || pass_token(nullptr)) return 7;
    return slot || view || token || seal.mark != 41;
}
