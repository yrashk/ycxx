// N3096 6.8.6.4. A discarded call cannot excuse an incompatible return value.
int *select_cell(short *p) {
    return p; //! error
}
