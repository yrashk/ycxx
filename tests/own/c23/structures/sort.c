// WG14 N3096 6.5.2.2, 6.5.16.1. Stable insertion sort with a caller's ordering.
#include "config.h"

struct Row {
    int key;
    int id;
};

typedef int (*Before)(const struct Row *, const struct Row *);

static int smaller(const struct Row *a, const struct Row *b) {
    return a->key < b->key;
}

static int larger(const struct Row *a, const struct Row *b) {
    return a->key > b->key;
}

static void sort(struct Row *rows, int count, Before before) {
    for (int i = 1; i < count; ++i) {
        struct Row row = rows[i];
        int j = i;
        while (j > 0 && before(&row, &rows[j - 1])) {
            rows[j] = rows[j - 1];
            --j;
        }
        rows[j] = row;
    }
}

int main(void) {
    struct Row rows[] = {{4, 0}, {-2, 1}, {4, 2}, {0, 3}, {-2, 4}};
    int ascending[] = {1, 4, 3, 0, 2};
    int descending[] = {0, 2, 3, 1, 4};
    sort(0, 0, smaller);
    sort(rows, 1, larger);
    sort(rows, 5, smaller);
    for (int i = 0; i < 5; ++i)
        if (rows[i].id != ascending[i])
            return 101;
    sort(rows, 5, larger);
    for (int i = 0; i < 5; ++i)
        if (rows[i].id != descending[i])
            return 102;
    return BONUS;
}
