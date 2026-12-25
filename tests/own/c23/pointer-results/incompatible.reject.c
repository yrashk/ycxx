// N3096 §§6.5.16.1p1, 6.8.6.4p3. The pointee types are incompatible.
int *convert(char *p) {
    return p; //! error@3:12
}
