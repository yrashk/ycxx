#include "api.h"

int post_up(const struct Counters *p, int i) {
    return p->words[i]++;
}

int pre_down(struct Counters *p, int i) {
    return --p->words[i];
}

int pre_up(struct Counters *p, int i) {
    return ++p->bytes[i];
}

int post_down(struct Counters *p, int i) {
    return p->bytes[i]--;
}

int advance(struct Counters *p, int i) {
    p->words[i++]++;
    --p->bytes[i++];
    return i;
}
