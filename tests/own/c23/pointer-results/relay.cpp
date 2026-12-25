extern "C" int *from_c(int *);

extern "C" int *relay(int *p) {
    int *q = from_c(p);
    if (q != p) return nullptr;
    *q += 1;
    return q;
}
