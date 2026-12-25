// N3096 6.2.1 and 6.5.2.2. The argument precedes the enumerator.
int observe(int);
int check(void) {
    return observe(Later); //! error:20
}
enum { Later = -7 };
