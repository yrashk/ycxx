// N3096 6.3.2.1 and 6.5.16. A const short element cannot be updated.
struct Frozen { const short delta[3]; };
int bad(struct Frozen *p, int i) {
    p->delta[i] += 1; //! error:17
    return 0;
}
