// N3096 6.5.16p2. A pointer to const yields a nonmodifiable lvalue.
const int *view(void);
void update(void) {
    view()[1] = 17; //! error
}
