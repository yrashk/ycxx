// N3096 6.7.4. Hosted main cannot be declared inline.
inline int main(void) { //! error
    return 0;
}
