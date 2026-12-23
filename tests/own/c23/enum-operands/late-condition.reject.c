// N3096 6.2.1 and 6.5.1. Earlier names cannot expose a later enumerator.
enum { Ready = 1 };
int check(int mode) {
    if (mode == Later) //! error:17
        return Ready;
    return mode;
}
enum { Later = -7 };
