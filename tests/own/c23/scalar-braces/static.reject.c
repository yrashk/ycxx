// N3096 6.7.10. Braces do not make a parameter constant.
int read(int input) {
    static int saved = {input,}; //! error
    return saved;
}
