// N3096 6.3.1.2, 6.5.2.4, 6.5.3.1 and 6.5.16.2. Both 2 and -1 convert to true.
// EXIT: 0
struct Flags {
    bool left : 1;
    _Bool active : 1;
    bool right : 1;
};

int add_one(struct Flags *p) {
    return p->active += 1;
}

int decrement(struct Flags *p) {
    return --p->active;
}

int old_value(struct Flags *p) {
    return p->active--;
}

int check(struct Flags *p) {
    p->left = true;
    p->active = true;
    p->right = false;
    if (add_one(p) != 1 || !p->active || !p->left || p->right) return 1;
    if (old_value(p) != 1 || p->active || !p->left || p->right) return 2;
    if (decrement(p) != 1 || !p->active || !p->left || p->right) return 3;
    if (decrement(p) != 0 || p->active || !p->left || p->right) return 4;
    if (old_value(p) != 0 || !p->active || !p->left || p->right) return 5;
    return 0;
}

int main(void) {
    struct Flags flags;
    return check(&flags);
}
