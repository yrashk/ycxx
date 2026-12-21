// WG14 N3096 6.5.2.1, 6.5.5, 6.7.2.2. Linear probing with tombstones.
#include "config.h"

enum State { empty, live, deleted };
struct Entry {
    enum State state;
    unsigned key;
    int value;
};

static int locate(struct Entry *table, unsigned key, int inserting) {
    int hole = -1;
    for (int i = 0; i < 5; ++i) {
        int index = (key % 5 + i) % 5;
        struct Entry *e = &table[index];
        if (e->state == live) {
            if (e->key == key)
                return index;
        } else {
            if (inserting && hole < 0)
                hole = index;
            if (e->state == empty)
                break;
        }
    }
    return hole;
}

static int put(struct Entry *table, unsigned key, int value) {
    int index = locate(table, key, 1);
    if (index >= 0) {
        table[index].key = key;
        table[index].value = value;
        table[index].state = live;
    }
    return index;
}

int main(void) {
    struct Entry table[5] = {};
    if (locate(table, 0, 0) != -1)
        return 101;
    for (int i = 0; i < 5; ++i)
        if (put(table, 4 + 5 * i, -i) != (4 + i) % 5)
            return 102;
    if (put(table, 29, 7) != -1 || locate(table, 29, 0) != -1)
        return 103;
    table[0].state = deleted;
    if (locate(table, 9, 0) != -1 || locate(table, 24, 0) != 3)
        return 104;
    if (put(table, 14, 8) != 1 || table[1].value != 8)
        return 105;
    if (put(table, 29, 7) != 0 || table[0].value != 7 || table[3].value != -4)
        return 106;
    return BONUS;
}
