// N3096 6.3.2.1 and 6.5.16p2. The pointed-to element is const.
struct Input { const int *words; };
void bad(struct Input *p, int i) {
    p->words[i] = 7; //! error:17
}
