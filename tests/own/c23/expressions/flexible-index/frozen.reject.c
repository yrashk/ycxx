// N3096 6.3.2.1 and 6.5.16. A mutable receiver still has const elements.
struct Frozen { int id; const int data[]; };
int bad(struct Frozen *p, int i) {
    p->data[i] = 19;
    return 0;
}
//! error@4:16
