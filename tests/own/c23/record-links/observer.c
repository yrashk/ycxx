#include "links.h"

static int matches(const struct Link *p, const struct Link *prev, const struct Link *next) {
    return p->prev == prev && p->next == next;
}

int main(void) {
    struct Link root = {11, nullptr, nullptr};
    struct Link left = {13, nullptr, nullptr};
    struct Link right = {17, nullptr, nullptr};
    struct Cursor saved = {nullptr, nullptr};

    reset(&root);
    if (!matches(&root, &root, &root)) return 1;
    insert_after(&root, &right);
    if (!matches(&root, &right, &right) || !matches(&right, &root, &root)) return 2;
    insert_after(&root, &left);
    if (!matches(&root, &right, &left) || !matches(&left, &root, &right) ||
        !matches(&right, &left, &root)) return 3;

    save_cursor(&saved, &root);
    if (saved.current != &left || saved.origin != &right) return 4;
    detach(saved.current);
    if (!matches(&left, nullptr, nullptr) || !matches(&root, &right, &right) ||
        !matches(&right, &root, &root)) return 5;
    detach(&right);
    if (!matches(&root, &root, &root) || !matches(&right, nullptr, nullptr)) return 6;
    save_cursor(&saved, &right);
    if (saved.current != nullptr || saved.origin != nullptr) return 7;
    if (root.stamp != 11 || left.stamp != 13 || right.stamp != 17) return 8;
    return 0;
}
