// N3096 6.7.10p11,18–22 and N3220 6.7.11p11,18–22.
// PEER: reset-pad-observer.cpp
// EXIT: 0
struct Entry {
    int id;
    int pad[2];
    unsigned mark;
};

struct Table {
    struct Entry entries[3];
    int limit;
};

struct Table inventory = {
    .entries[0].id = 11,
    .entries[0].mark = 12,
    .entries[1].id = 21,
    .entries[1].mark = 22,
    .entries[2].id = 31,
    .entries[2].mark = 32,
    // Replacing just the array preserves both siblings.
    .entries[0].pad = {},
    // A whole entry replacement defaults both omitted siblings.
    .entries[1] = { .pad = {} },
    // After the array, resume at mark and then leave the outer array.
    .entries[2].pad = {}, 33, 40
};

int observe(void);

int main(void) {
    return observe();
}
