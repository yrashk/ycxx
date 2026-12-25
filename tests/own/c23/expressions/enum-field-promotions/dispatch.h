#include "expr.h"

int via_arrow(const struct Expr *e) {
    switch (e->op) {
    case Low: return 11;
    case High: return 22;
    default: return 33;
    }
}

int via_dot(const struct Expr *e) {
    switch ((*e).op) {
    case Low: return 11;
    case High: return 22;
    default: return 33;
    }
}

int direction(const struct Expr *e) {
    switch (e->delta) {
    case Down: return -1;
    case Up: return 1;
    default: return 0;
    }
}

int selected(const struct Expr *e) {
    return e->op == High;
}

int signed_half(const struct Expr *e) {
    return e->delta / 2;
}

int shifted_half(const struct Expr *e) {
    return (e->op - 1) / 2;
}
