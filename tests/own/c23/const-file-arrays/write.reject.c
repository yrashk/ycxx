// N3096 6.5.16. Subscripted elements retain const qualification.
static const int row[] = {4, 6};

void change(void) {
    row[1] = 3; //! error
}
