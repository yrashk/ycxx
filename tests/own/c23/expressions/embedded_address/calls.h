#include "api.h"

void change(struct Console *p, int value) {
    turn(&p->right, value);
    reset(&p->left);
}

int check(const struct Console *p) {
    return inspect(&p->left, &p->right);
}
