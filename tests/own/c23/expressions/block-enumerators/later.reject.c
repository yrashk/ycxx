// N3096 6.2.1. A later enumerator cannot supply a value here.
int later(void) {
    enum { First = Last, Last = 4 };
    return First;
}
//! error@3:20
