// N3096 6.5.2.1. Two pointer operands cannot perform subscripting.
int read_at(int *index) {
    int values[] = {"abc"[index]}; //! error
    return values[0];
}
