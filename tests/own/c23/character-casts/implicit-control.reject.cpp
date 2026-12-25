// [conv.ptr]. A character pointer still requires an explicit conversion.
void check(int *p) {
    unsigned char *bytes = p; //! error
}
