// N3096 6.5.2.1p1. An index must have integer type.
int *view(void);
void update(int *p) {
    view()[p]--; //! error
}
