// N3096 6.6. A pointer variable's stored value is not an address constant.
int target;
int *source = &target;
void check(void) {
    static int *p = source; //! error
}
