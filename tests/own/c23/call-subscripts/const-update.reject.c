// N3096 6.5.2.4p1. Postfix increment requires a modifiable lvalue.
const int *view(void);
void update(void) {
    view()[0]++; //! error
}
