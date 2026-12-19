// N3220 6.5.3.3 and 6.5.17.2.
static void clear(short *p) {
    *p = 0;
}

void attempt(void) {
    const short values[] = {42};
    clear(values); //! error
}
