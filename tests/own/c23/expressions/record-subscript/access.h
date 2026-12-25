#include "record.h"

int read_key(const struct Entry *p, int i) {
    int key = p[i].key;
    return key;
}

int converted(const Entry *p, int i) {
    unsigned int key = p[i].key;
    return key == 0xfffffffdU;
}

int high(const Symbol *p, int i) {
    unsigned int key = p[i].key;
    return key == 0xf1234567U;
}

int position(Entry *table, int index, struct Entry *expected) {
    struct Entry *slot = &table[index];
    return slot == expected;
}

int view(const Entry *table, int index, const Entry *expected) {
    const Entry *slot = &table[index];
    return slot == expected;
}
