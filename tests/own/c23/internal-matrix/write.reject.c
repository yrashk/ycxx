// N3096 6.5.16. A const matrix has no modifiable elements.
static const int rows[2][2] = {{2}, {3}};

void clear(void) {
    rows[1][0] = 0; //! error
}
