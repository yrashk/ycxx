// N3096 6.4.2.2, 6.3.2.1 and 6.5.2.2. Decay preserves the element qualification.
void rewrite(char *);
int verify(int i) {
    rewrite(__func__); //! error:13
    return i;
}
