#include "api.h"

Item *identity(struct Frame *source) {
    return source;
}

struct Frame *current(Item **link) {
    Item *result = *link;
    return result;
}

const Item *observe(const struct Frame *const *link) {
    const struct Frame *result = *link;
    return result;
}

const struct Frame *as_const(Item *source) {
    return source;
}

Token *pass_token(struct Seal *source) {
    return source;
}

struct Seal *read_token(Token **link) {
    Token *result = *link;
    return result;
}
