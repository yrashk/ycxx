// N3096 6.6 and 6.7.10. Address formation still needs a constant index.
int row[3];

int read_at(int i) {
    static int *selected = &row[i]; //! error
    return *selected;
}
