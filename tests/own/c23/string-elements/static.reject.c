// N3096 6.6 and 6.7.10. The index requires a runtime parameter read.
int read_at(int index) {
    static int values[1] = {"abc"[index]}; //! error
    return values[0];
}
