struct Widths {
    unsigned int u3 : 3;
    unsigned int u8 : 8;
    unsigned int u10 : 10;
    unsigned int u16 : 16;
    unsigned int u17 : 17;
    unsigned int u32 : 32;
};

#define KIND(x) _Generic(x, unsigned char: 1, unsigned short: 2, unsigned int: 3, int: 4, default: 5)
#define MATCH(field, type_id, bytes, promoted_id) \
    (KIND((p->field = n)) == type_id && sizeof((p->field = n)) == bytes && \
     KIND(+(p->field = n)) == promoted_id && \
     KIND((p->field += n)) == type_id && sizeof((p->field += n)) == bytes && \
     KIND(+(p->field += n)) == promoted_id && \
     KIND(++p->field) == type_id && sizeof(++p->field) == bytes && \
     KIND(+(++p->field)) == promoted_id && \
     KIND(p->field++) == type_id && sizeof(p->field++) == bytes && \
     KIND(+(p->field++)) == (promoted_id == 3 ? 3 : POST))

int inspect(struct Widths *p, int n) {
    if (!MATCH(u3, K3, B3, 4)) return 1;
    if (!MATCH(u8, K8, B8, 4)) return 2;
    if (!MATCH(u10, K10, B10, 4)) return 3;
    if (!MATCH(u16, K16, B16, 4)) return 4;
    if (!MATCH(u17, K17, 4, 4)) return 5;
    if (!MATCH(u32, 3, 4, 3)) return 6;
    return 0;
}

int main(void) {
    // Neither sizeof nor a generic selection evaluates these assignments.
    return inspect(0, 5);
}
