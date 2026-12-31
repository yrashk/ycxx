// N3096 6.5.2.4p1. Postfix increment requires a writable element.
struct Input { const int *words; };
int bad(struct Input *p) {
    return p->words[1]++; //! error:23
}
