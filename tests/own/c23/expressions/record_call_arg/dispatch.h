#include "api.h"

int direct_pair(int n) {
    return consume_pair(make_pair(n), 5);
}

int direct_block(int n) {
    return consume_block(make_block(n), 7);
}

int apply_pair(ReadPair read, int n) {
    return read(make_pair(++n), 11);
}

int apply_block(ReadBlock read, int n) {
    return read(make_block(n), 13);
}
