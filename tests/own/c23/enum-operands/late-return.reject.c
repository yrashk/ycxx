// N3096 6.2.1 and 6.8.6.4. The return precedes the enumerator.
int check(void) {
    return Later; //! error:12
}
enum { Later = -7 };
