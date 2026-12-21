// [dcl.link]. The definition of change is in C.
extern "C" int change(int *p);

extern "C" int observe(int *p) {
    change(p);
    return *p;
}
