// [conv.array]. The address of an array is distinct from its decay.
void check() {
    int a[3];
    int *p = &a; //! error
}
