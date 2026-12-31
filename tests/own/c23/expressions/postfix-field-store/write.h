#include "api.h"

void emit(struct Writer *p, int x) {
    *p->cursor++ = (unsigned char)x;
}

void replace_word(struct Writer *p, int x) {
    *p->word = x;
}

void emit_word(struct Writer *p, int x) {
    *p->word++ = x;
}

void skip_byte(struct Writer *p) {
    p->cursor++;
}
