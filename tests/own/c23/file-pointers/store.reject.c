// N3096 6.5.16. The pointer itself is const.
static int *const p;
void clear(void) {
    p = nullptr; //! error
}
